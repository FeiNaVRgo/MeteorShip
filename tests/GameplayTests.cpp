// Gameplay rules that don't need a running game: how a turret's deck resolves utility
// spells, who is credited with damage, steering, and health.

#include <optional>

#include "TestFramework.h"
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
