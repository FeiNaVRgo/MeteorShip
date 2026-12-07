#include "game/Systems/Health/Damage.h"

#include <algorithm>

#include "game/Components/Damage.h"
#include "game/Components/Health.h"
#include "game/Components/PilotStats.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Queries.h"

namespace ms::systems {
    bool dealDamage(engine::World& world, const engine::ecs::Entity target, const DamageInfo& damage) {
        auto& ecs = world.getECS();
        // written so that NaN fails too
        if (!(damage.amount > 0.f)) return false;
        const auto* before = ecs.tryGetComponent<components::Health>(target);
        // a dead or invulnerable target takes nothing: no resistances, no hooks
        if (!before || before->dead || before->invulnerableFor > 0.f) return false;
        const auto credited = responsibleFor(ecs, damage.source);

        // what the pilot of whoever dealt it adds ("stats": damage)
        float amount = damage.amount;
        if (const auto* pilot = ecs.tryGetComponent<components::PilotStats>(credited)) amount *= std::max(0.f, pilot->damage);
        // its resistances to this type ("resistances": 0 = immune, 0.5 = half...)
        if (const auto* resistances = ecs.tryGetComponent<components::Resistances>(target)) {
            amount *= std::max(0.f, resistances->factorFor(damage.type));
        }
        // then its own on_damage, which may change the amount (armour, shields, a second life)
        if (const auto* onDamage = ecs.tryGetComponent<components::OnDamage>(target); onDamage && onDamage->hook) {
            const auto hook = onDamage->hook; // a copy: the hook may change the entity's components
            components::DamageContext context{.world = world, .entity = target, .amount = amount,
                                              .damageType = damage.type, .critical = damage.critical,
                                              .source = credited, .health = before->current};
            hook(context);
            amount = context.amount;
        }
        if (!(amount > 0.f)) return false;

        // looked up again: the hook may have added entities, which moves components
        auto* health = ecs.tryGetComponent<components::Health>(target);
        if (!health) return false;
        const float threshold = health->max * LowHealthFraction;
        const bool wasAbove = health->current > threshold;
        // applyDamage refuses a dead or invulnerable target; only a hit that landed claims the kill
        if (!health->applyDamage(amount)) return false;
        const bool nowLow = wasAbove && health->current <= threshold && !health->isDepleted();
        health->lastAttacker = credited;

        // read before the effects run: they add entities, which may move components
        const auto position = damage.position ? damage.position : positionOf(ecs, target);
        const ActionDetails details{
            .amount = amount,
            .critical = damage.critical,
            .damageType = damage.type,
            .source = health->lastAttacker,
            .projectile = ecs.hasComponent<components::Projectile>(damage.source) ? damage.source : engine::ecs::NullEntity,
        };

        // for Lua's on_entity_damaged and any C++ listener, after this step
        world.getEventDispatcher().push(engine::Event::EntityDamaged{
            .entity = target, .source = details.source, .amount = amount, .critical = damage.critical});
        // the flash, the blink and the sound are "hit" / "player_hit" effects in actions.json
        triggerAction(world, "hit", target, position, details);
        if (damage.critical) triggerAction(world, "crit", target, position, details);
        if (nowLow) triggerAction(world, "low_health", target, position, details);
        return true;
    }
}
