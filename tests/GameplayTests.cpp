// Gameplay rules that don't need a running game: how a turret's deck resolves utility
// spells, enemy shot requests, who is credited with damage, steering, and health.

#include <limits>
#include <optional>

#include "TestFramework.h"
#include "Components/EnemyWeapons.h"
#include "Components/Health.h"
#include "Components/Projectile.h"
#include "Components/Rigidbody.h"
#include "ECS/ECS.h"
#include "Inventory/Payload.h"
#include "Inventory/Spell.h"
#include "Inventory/Turret.h"
#include "Systems/Health/Damage.h"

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
        inventory::Turret turret{"Test turret", std::nullopt, spells.size(),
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

TEST(damage_from_a_projectile_is_credited_to_its_shooter) {
    ecs::ECS ecs;
    ecs.registerComponent<components::Projectile>();
    const auto shooter = ecs.createEntity();
    const auto bullet = ecs.createEntity();
    ecs.addComponent<components::Projectile>(bullet).owner = shooter;

    CHECK(systems::responsibleFor(ecs, bullet) == shooter);
    // anything else (an enemy ramming, a Lua script naming itself) is its own source
    CHECK(systems::responsibleFor(ecs, shooter) == shooter);
    CHECK(systems::responsibleFor(ecs, ecs::NullEntity) == ecs::NullEntity);
}

TEST(steering_sets_a_target_instead_of_the_velocity) {
    components::Rigidbody body{.velocity = {50.f, 0.f}, .maxAcceleration = 100.f};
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
