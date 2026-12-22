#include "game/Combat/DealDamage.h"
#include "game/Combat/CombatEvents.h"

#include <algorithm>

#include "game/Combat/Damage.h"
#include "game/Combat/Health.h"
#include "engine/ECS/World.h"
#include "game/Combat/Queries.h"
#include "game/Ship/Traits.h"

namespace ms::combat {
    bool dealDamage(engine::World& world, const engine::ecs::Entity target, const DamageInfo& damage) {
        auto& ecs = world.getECS();
        // written so that NaN fails too
        if (!(damage.amount > 0.f)) return false;
        const auto* before = ecs.tryGetComponent<Health>(target);
        // a dead or invulnerable target takes nothing: no resistances, no hooks
        if (!before || before->dead || before->invulnerableFor > 0.f) return false;
        const auto credited = responsibleFor(ecs, damage.source);

        // what the ship's pilot and items add, when it dealt it ("stats": damage)
        float amount = damage.amount * ship::statsOf(ecs, credited).damage;
        // its resistances to this type ("resistances": 0 = immune, 0.5 = half...)
        if (const auto* resistances = ecs.tryGetComponent<Resistances>(target)) {
            amount *= std::max(0.f, resistances->factorFor(damage.type));
        }
        // then the hooks, each on what the one before it left: what the pilot and items of whoever
        // deals it make of it, then its own on_damage (armour, shields, a second life), and for
        // the ship its pilot's and its items'
        DamageContext context{.world = world, .entity = target, .amount = amount,
                              .damageType = damage.type, .critical = damage.critical,
                              .source = credited, .health = before->current};
        ship::runDealDamageTraits(ecs, context);
        if (const auto* onDamage = ecs.tryGetComponent<OnDamage>(target); context.amount > 0.f && onDamage && onDamage->hook) {
            const auto hook = onDamage->hook; // a copy: the hook may change the entity's components
            hook(context);
        }
        ship::runDamageTraits(ecs, context);
        amount = context.amount;
        if (!(amount > 0.f)) return false;

        // looked up again: the hook may have added entities, which moves components
        auto* health = ecs.tryGetComponent<Health>(target);
        if (!health) return false;
        const float threshold = health->max * LowHealthFraction;
        const bool wasAbove = health->current > threshold;
        // applyDamage refuses a dead or invulnerable target; only a hit that landed claims the kill
        if (!health->applyDamage(amount)) return false;
        const bool nowLow = wasAbove && health->current <= threshold && !health->isDepleted();
        health->lastAttacker = credited;

        // read before the effects run: they add entities, which may move components
        const auto position = damage.position.value_or(positionOf(ecs, target).value_or(sf::Vector2f{}));
        const auto source = health->lastAttacker;
        const auto projectile = ecs.hasComponent<Projectile>(damage.source) ? damage.source : engine::ecs::NullEntity;

        // the flash, the blink and the sound are "hit" / "player_hit" effects in actions.json;
        // Lua's on_entity_damaged and C++ listeners hear it after the step
        world.raise(EntityDamaged{.entity = target, .source = source, .projectile = projectile, .amount = amount,
                                  .critical = damage.critical, .damageType = damage.type, .position = position,
                                  .action = damage.effects});
        if (damage.critical) world.raise(CriticalHit{.entity = target, .source = source, .amount = amount, .position = position});
        if (nowLow) world.raise(LowHealth{.entity = target, .position = position});
        return true;
    }
}
