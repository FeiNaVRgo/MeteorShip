#include "game/Combat/DealDamage.h"
#include "game/Combat/CombatEvents.h"

#include <algorithm>

#include "game/Combat/Damage.h"
#include "game/Combat/Health.h"
#include "game/Pilots/PilotStats.h"
#include "engine/ECS/World.h"
#include "game/Drawing/Actions.h"
#include "game/Combat/Queries.h"

namespace ms::combat {
    bool dealDamage(engine::World& world, const engine::ecs::Entity target, const DamageInfo& damage) {
        auto& ecs = world.getECS();
        // written so that NaN fails too
        if (!(damage.amount > 0.f)) return false;
        const auto* before = ecs.tryGetComponent<Health>(target);
        // a dead or invulnerable target takes nothing: no resistances, no hooks
        if (!before || before->dead || before->invulnerableFor > 0.f) return false;
        const auto credited = responsibleFor(ecs, damage.source);

        // what the pilot of whoever dealt it adds ("stats": damage)
        float amount = damage.amount;
        if (const auto* pilot = ecs.tryGetComponent<pilots::PilotStats>(credited)) amount *= std::max(0.f, pilot->damage);
        // its resistances to this type ("resistances": 0 = immune, 0.5 = half...)
        if (const auto* resistances = ecs.tryGetComponent<Resistances>(target)) {
            amount *= std::max(0.f, resistances->factorFor(damage.type));
        }
        // then its own on_damage, which may change the amount (armour, shields, a second life)
        if (const auto* onDamage = ecs.tryGetComponent<OnDamage>(target); onDamage && onDamage->hook) {
            const auto hook = onDamage->hook; // a copy: the hook may change the entity's components
            DamageContext context{.world = world, .entity = target, .amount = amount,
                                              .damageType = damage.type, .critical = damage.critical,
                                              .source = credited, .health = before->current};
            hook(context);
            amount = context.amount;
        }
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
        const auto position = damage.position ? damage.position : positionOf(ecs, target);
        const drawing::ActionDetails details{
            .amount = amount,
            .critical = damage.critical,
            .damageType = damage.type,
            .source = health->lastAttacker,
            .projectile = ecs.hasComponent<Projectile>(damage.source) ? damage.source : engine::ecs::NullEntity,
        };

        // for Lua's on_entity_damaged and any C++ listener, after this step
        world.getEventDispatcher().push(combat::EntityDamaged{
            .entity = target, .source = details.source, .amount = amount, .critical = damage.critical});
        // the flash, the blink and the sound are "hit" / "player_hit" effects in actions.json
        drawing::triggerAction(world, "hit", target, position, details);
        if (damage.critical) drawing::triggerAction(world, "crit", target, position, details);
        if (nowLow) drawing::triggerAction(world, "low_health", target, position, details);
        return true;
    }
}
