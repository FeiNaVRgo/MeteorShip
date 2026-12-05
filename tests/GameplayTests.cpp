// Gameplay rules that don't need a running game: how a turret's deck resolves utility
// spells, enemy shot requests, who is credited with damage, steering, and health.

#include <cmath>
#include <limits>
#include <optional>

#include "TestFramework.h"
#include "game/Components/EnemyWeapons.h"
#include "game/Components/Health.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Rigidbody.h"
#include "engine/ECS/ECS.h"
#include "game/Inventory/Payload.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "game/Systems/Health/Damage.h"

using namespace ms;

namespace {
    inventory::Spell utilitySpell(inventory::ProjectileStats stats = {}) {
        return inventory::Spell{"Blink", inventory::Utility{[](inventory::CastContext&) {}, std::move(stats)}};
    }

    inventory::Spell boltSpell(inventory::ProjectileStats stats = {.lifeTime = 1.f}) {
        return inventory::Spell{"Bolt", inventory::Projectile{std::move(stats)}};
    }

    // a turret with these spells in its slots, in order, casting `perCast` at a time
    inventory::Turret turretWith(std::initializer_list<inventory::Spell> spells, const std::size_t perCast) {
        inventory::Turret turret{"Test turret", std::nullopt,
                                 {.spellsPerCast = perCast, .capacity = spells.size()}};
        std::size_t slot = 0;
        for (const auto& spell : spells) turret.setSpell(slot++, spell);
        return turret;
    }
}

TEST(utility_spell_is_cast_as_a_shot_of_its_own) {
    auto turret = turretWith({utilitySpell(), boltSpell()}, 2);
    inventory::Payload payload(&turret);
    const auto& groups = payload.gatherPayloadedSpells();
    CHECK(groups.size() == 1);
    const auto& shots = groups.front().resolvedSpells;
    CHECK(shots.size() == 2);
    // castSpell runs the first and makes a projectile of the second
    CHECK(shots[0].spell.isUtility());
    CHECK(shots[0].payload.empty());
    CHECK(shots[1].spell.isProjectile());
}

TEST(utility_spell_costs_mana_and_uses_like_any_spell) {
    auto turret = turretWith({utilitySpell({.uses = 2, .manaDrain = 15.f})}, 1);
    const float manaBefore = turret.getMana();
    inventory::Payload payload(&turret);
    CHECK(payload.gatherPayloadedSpells().front().resolvedSpells.size() == 1);
    CHECK(turret.getMana() == manaBefore - 15.f);
    CHECK(turret.begin()->getStats().uses == 1);
}

TEST(utility_spell_after_a_trigger_is_released_by_it) {
    // a timer bolt carries the next spell as its payload; releasing it casts the utility
    auto turret = turretWith({boltSpell({.lifeTime = 1.f, .triggerType = inventory::TriggerType::Timer}),
                              utilitySpell()},
                             1);
    inventory::Payload payload(&turret);
    const auto& shots = payload.gatherPayloadedSpells().front().resolvedSpells;
    CHECK(shots.size() == 1);
    CHECK(shots[0].payload.size() == 1);
    CHECK(shots[0].payload[0].spell.isUtility());
}

namespace {
    inventory::Spell addTriggerSpell() {
        return inventory::Spell{"Add Trigger",
                                inventory::Other{{.manaDrain = 10.f}, inventory::TriggerType::Collision}};
    }

    inventory::Spell modifierSpell(inventory::ProjectileStats stats) {
        return inventory::Spell{"Mod", inventory::ProjectileModifier{{}, std::move(stats)}};
    }
}

TEST(add_trigger_fires_the_next_projectile_carrying_the_spell_after_it) {
    auto turret = turretWith({addTriggerSpell(), boltSpell({.manaDrain = 5.f, .lifeTime = 1.f}),
                              boltSpell({.manaDrain = 7.f, .lifeTime = 1.f})},
                             1);
    const float manaBefore = turret.getMana();
    inventory::Payload payload(&turret);
    const auto& shots = payload.gatherPayloadedSpells().front().resolvedSpells;
    CHECK(shots.size() == 1);
    CHECK(shots[0].finalStats.triggerType == inventory::TriggerType::Collision);
    CHECK(shots[0].payload.size() == 1);
    CHECK(shots[0].payload[0].finalStats.manaDrain == 7.f);
    // Add Trigger and the payload are paid for, the target is free
    CHECK(turret.getMana() == manaBefore - 17.f);
}

TEST(add_trigger_copies_modifiers_for_free_and_ignores_the_targets_side_effects) {
    auto turret = turretWith({addTriggerSpell(),
                              modifierSpell({.manaDrain = 20.f, .castDelay = 0.1f, .damage = 5.f}),
                              boltSpell({.castDelay = 0.5f, .spreadModification = 3.f, .critChanceBonus = 10.f,
                                         .damage = 10.f, .lifeTime = 1.f, .triggerType = inventory::TriggerType::Timer}),
                              boltSpell()},
                             1);
    const float manaBefore = turret.getMana();
    inventory::Payload payload(&turret);
    const auto& group = payload.gatherPayloadedSpells().front();
    const auto& shot = group.resolvedSpells.at(0);
    CHECK(shot.finalStats.damage == 15.f);
    CHECK(!shot.finalStats.spreadModification);
    CHECK(!shot.finalStats.critChanceBonus);
    CHECK(shot.finalStats.triggerType == inventory::TriggerType::Collision); // its own trigger is replaced
    CHECK(turret.getMana() == manaBefore - 10.f);
    CHECK(std::abs(group.castDelay - 0.1f) < 1e-5f); // the modifier's delay counts, the target's doesn't
}

TEST(add_trigger_skips_multicasts_and_affects_only_its_target) {
    auto twin = inventory::Spell{"Twin", inventory::Multicast{2}};
    // twin draws Add Trigger (bolt 1 carrying bolt 2) and then bolt 3, a plain shot; the
    // multicast after Add Trigger is skipped and discarded
    // (one more bolt at the end, so the deck isn't spent and the cursor shows the discards)
    auto turret = turretWith({twin, addTriggerSpell(), twin, boltSpell(), boltSpell(), boltSpell(), boltSpell()}, 1);
    inventory::Payload payload(&turret);
    const auto& group = payload.gatherPayloadedSpells().front();
    CHECK(group.resolvedSpells.size() == 2);
    CHECK(group.resolvedSpells[0].payload.size() == 1);
    CHECK(group.resolvedSpells[1].finalStats.triggerType == inventory::TriggerType::None);
    CHECK(turret.getDeckCursor() == 6);
}

TEST(add_trigger_fails_without_a_projectile_to_target) {
    // a utility spell has no projectile: nothing is fired and the deck is left as it was
    auto turret = turretWith({addTriggerSpell(), modifierSpell({.damage = 5.f}), utilitySpell(), boltSpell()}, 1);
    const float manaBefore = turret.getMana();
    inventory::Payload payload(&turret);
    CHECK(payload.gatherPayloadedSpells().empty());
    CHECK(turret.getDeckCursor() == 1);
    CHECK(turret.getMana() == manaBefore - 10.f);
}

TEST(add_trigger_with_nothing_to_carry_casts_the_target_as_it_is) {
    // the modifier after it is no payload; it keeps the deck from being spent
    auto turret = turretWith({addTriggerSpell(), boltSpell({.manaDrain = 5.f, .castDelay = 0.2f, .lifeTime = 1.f}),
                              modifierSpell({.damage = 1.f})},
                             1);
    const float manaBefore = turret.getMana();
    inventory::Payload payload(&turret);
    const auto& groups = payload.gatherPayloadedSpells();
    const auto& shot = groups.front().resolvedSpells.at(0);
    CHECK(shot.finalStats.triggerType == inventory::TriggerType::None);
    CHECK(shot.payload.empty());
    CHECK(turret.getMana() == manaBefore - 10.f);
    CHECK(turret.getDeckCursor() == 2);
    CHECK(std::abs(groups.front().castDelay - 0.2f) < 1e-5f); // cast as it is: its delay counts
}

TEST(add_timer_gives_the_target_its_timer) {
    auto addTimer = inventory::Spell{
        "Add Timer", inventory::Other{{.manaDrain = 20.f, .timerLifeTime = 0.33f}, inventory::TriggerType::Timer}};
    auto turret = turretWith({addTimer, boltSpell({.lifeTime = 1.f, .timerLifeTime = 2.f}), boltSpell()}, 1);
    inventory::Payload payload(&turret);
    const auto& shot = payload.gatherPayloadedSpells().front().resolvedSpells.at(0);
    CHECK(shot.finalStats.triggerType == inventory::TriggerType::Timer);
    CHECK(shot.finalStats.timerLifeTime == 0.33f);
    CHECK(shot.payload.size() == 1);
}

TEST(damage_from_a_projectile_is_credited_to_its_shooter) {
    engine::ecs::ECS ecs;
    ecs.registerComponent<components::Projectile>();
    const auto shooter = ecs.createEntity();
    const auto bullet = ecs.createEntity();
    ecs.addComponent<components::Projectile>(bullet).owner = shooter;

    CHECK(systems::responsibleFor(ecs, bullet) == shooter);
    // anything else (an enemy ramming, a Lua script naming itself) is its own source
    CHECK(systems::responsibleFor(ecs, shooter) == shooter);
    CHECK(systems::responsibleFor(ecs, engine::ecs::NullEntity) == engine::ecs::NullEntity);
}

TEST(steering_sets_a_target_instead_of_the_velocity) {
    engine::components::Rigidbody body{.velocity = {50.f, 0.f}, .maxAcceleration = 100.f};
    body.steer({0.f, 30.f});
    CHECK(body.steering);
    CHECK(body.desiredVelocity == sf::Vector2f(0.f, 30.f));
    // knockback added to velocity survives until MovementSystem blends it away
    CHECK(body.velocity == sf::Vector2f(50.f, 0.f));
    body.stopSteering();
    CHECK(!body.steering);
}

TEST(health_ignores_damage_while_invulnerable_or_dead) {
    components::Health health{.current = 10.f, .max = 10.f, .invulnerabilityTime = 0.5f};
    CHECK(health.applyDamage(4.f));
    CHECK(health.current == 6.f);
    CHECK(!health.applyDamage(4.f)); // invulnerable for 0.5 s
    CHECK(health.current == 6.f);
    health.invulnerableFor = 0.f;
    health.dead = true;
    CHECK(!health.applyDamage(4.f));
    CHECK(health.current == 6.f);
}

TEST(enemy_turret_takes_one_shot_request_per_step) {
    components::EnemyWeapons weapons{.turrets = {inventory::Turret{"A"}, inventory::Turret{"B"}}};
    CHECK(weapons.ready(0));
    CHECK(weapons.requestShot(0, 1.5f));
    // asked once already: a second request in the same step is refused
    CHECK(!weapons.ready(0));
    CHECK(!weapons.requestShot(0, 0.f));
    CHECK(weapons.requested.size() == 1);
    CHECK(weapons.requested.front().turret == 0);
    CHECK(weapons.requested.front().angle == 1.5f);
    // the other turret is still free; fire_all takes only what is ready
    CHECK(weapons.requestAll(0.5f) == 1);
    CHECK(weapons.requested.size() == 2);
}

TEST(enemy_shot_request_rejects_bad_turrets_and_angles) {
    components::EnemyWeapons weapons{.turrets = {inventory::Turret{"A"}}};
    CHECK(!weapons.requestShot(1, 0.f)); // no second turret
    CHECK(!weapons.requestShot(0, std::numeric_limits<float>::quiet_NaN()));
    CHECK(!weapons.requestShot(0, std::numeric_limits<float>::infinity()));
    CHECK(weapons.requested.empty());
    CHECK(weapons.autoFire); // auto fire stays on unless the JSON turns it off
}

TEST(modifier_changes_the_damage_type_of_shots_after_it) {
    inventory::ProjectileStats bolt{.damage = 10.f, .lifeTime = 1.f};
    CHECK(!bolt.damageType); // projectile damage unless something says otherwise
    bolt.combine({.damageType = components::DamageType::Fire});
    CHECK(bolt.damageType == components::DamageType::Fire);
    bolt.combine({.damage = 2.f}); // a modifier without a type keeps it
    CHECK(bolt.damageType == components::DamageType::Fire);
    CHECK(bolt.damage == 12.f);
}

TEST(formation_function_lays_out_the_shots_or_falls_back) {
    // a function's angles are used when it gives one per shot
    const inventory::SpellFormation fan{[](const std::size_t count, const float base) {
        std::vector<float> angles;
        for (std::size_t i = 0; i < count; ++i) angles.push_back(base + static_cast<float>(i));
        return std::optional(angles);
    }};
    CHECK(fan.hasFunction());
    CHECK(fan.calculateAngles(3, 1.f) == std::vector<float>({1.f, 2.f, 3.f}));

    // no answer, or the wrong number of angles: the built-in layout (here "none": the
    // callers send every shot straight along the one angle it gives)
    const auto straight = inventory::SpellFormation{}.calculateAngles(3, 1.f);
    const inventory::SpellFormation broken{[](std::size_t, float) { return std::optional(std::vector<float>{0.5f}); }};
    CHECK(broken.calculateAngles(3, 1.f) == straight);
    const inventory::SpellFormation failed{[](std::size_t, float) { return std::optional<std::vector<float>>{}; }};
    CHECK(failed.calculateAngles(3, 1.f) == straight);

    // the built-in layouts are unchanged
    CHECK(inventory::SpellFormation{inventory::FormationType::Behind}.calculateAngles(2, 0.f).size() == 2);
}

TEST(turret_reports_the_step_its_recharge_finishes) {
    auto turret = turretWith({boltSpell()}, 1);
    inventory::Payload payload(&turret);
    payload.gatherPayloadedSpells(); // the one spell is cast: the deck is spent, recharge starts
    CHECK(!turret.readyToShoot());
    CHECK(!turret.updateCooldown(0.01f));     // still recharging
    CHECK(turret.updateCooldown(10.f));       // this step finished it: "recharge"
    CHECK(!turret.updateCooldown(0.01f));     // and only once
    CHECK(turret.readyToShoot());
}

namespace {
    // ages a projectile by whole simulation steps, as ProjectileSystem does
    void fly(components::Projectile& projectile, const int steps) {
        for (int step = 0; step < steps; ++step) projectile.age += engine::utility::SimulationStep;
    }
}

TEST(piercing_shot_hurts_everyone_from_its_fifth_step) {
    components::Projectile shot;
    shot.piercing = true;
    fly(shot, components::PiercingFriendlyFireSteps - 1);
    CHECK(!shot.piercingFriendlyFire());
    fly(shot, 1);
    CHECK(shot.piercingFriendlyFire());

    components::Projectile plain; // without piercing, never
    fly(plain, 600);
    CHECK(!plain.piercingFriendlyFire());
}

TEST(a_target_takes_a_projectiles_damage_once) {
    constexpr engine::ecs::Entity target = 7;
    components::Projectile shot;
    CHECK(shot.claimDamage(target));
    fly(shot, 1);
    CHECK(!shot.claimDamage(target));
    CHECK(shot.claimDamage(target + 1)); // another target is hurt once too
    shot.damagedEntities.clear();        // what Lua's clear_damaged_entities does
    CHECK(shot.claimDamage(target));
}

TEST(piercing_shot_hurts_a_target_every_step_it_is_inside) {
    constexpr engine::ecs::Entity target = 7;
    components::Projectile shot;
    shot.piercing = true;
    CHECK(shot.claimDamage(target));
    CHECK(!shot.claimDamage(target)); // never twice in one step (a hit and its own blast)
    for (int step = 0; step < 5; ++step) {
        fly(shot, 1);
        CHECK(shot.claimDamage(target));
    }
}

TEST(damage_every_spaces_out_a_piercing_shots_damage) {
    constexpr engine::ecs::Entity target = 7;
    components::Projectile shot;
    shot.piercing = true;
    shot.damageEvery = 3.f * engine::utility::SimulationStep;
    CHECK(shot.claimDamage(target));
    int hits = 0;
    for (int step = 0; step < 9; ++step) {
        fly(shot, 1);
        if (shot.claimDamage(target)) ++hits;
    }
    CHECK(hits == 3); // steps 3, 6 and 9
}

TEST(a_modifier_sets_damage_every) {
    inventory::ProjectileStats stats{.damageEvery = 0.5f};
    stats.combine({.damage = 2.f});
    CHECK(stats.damageEvery == 0.5f); // a modifier without it leaves it
    stats.combine({.damageEvery = 0.1f});
    CHECK(stats.damageEvery == 0.1f);
}
