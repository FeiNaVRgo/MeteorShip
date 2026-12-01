#include "Damage.h"

#include "Components/Health.h"
#include "ECS/World.h"
#include "Systems/Drawing/Actions.h"
#include "Systems/Queries.h"

namespace ms::systems {
    bool dealDamage(World& world, const ecs::Entity target, const DamageInfo& damage) {
        auto& ecs = world.getECS();
        // written so that NaN fails too
        if (!(damage.amount > 0.f)) return false;
        auto* health = ecs.tryGetComponent<components::Health>(target);
        // applyDamage refuses a dead or invulnerable target; only a hit that landed claims the kill
        if (!health || !health->applyDamage(damage.amount)) return false;
        health->lastAttacker = responsibleFor(ecs, damage.source);

        // read before the effects run: they add entities, which may move components
        const auto position = damage.position ? damage.position : positionOf(ecs, target);
        const ActionDetails details{
            .amount = damage.amount,
            .critical = damage.critical,
            .damageType = damage.type,
            .source = health->lastAttacker,
            .projectile = ecs.hasComponent<components::Projectile>(damage.source) ? damage.source : ecs::NullEntity,
        };

        // for Lua's on_entity_damaged and any C++ listener, after this step
        world.getEventDispatcher().push(Event::EntityDamaged{
            .entity = target, .source = details.source, .amount = damage.amount, .critical = damage.critical});
        // the flash, the blink and the sound are "hit" / "player_hit" effects in actions.json
        triggerAction(world, "hit", target, position, details);
        if (damage.critical) triggerAction(world, "crit", target, position, details);
        return true;
    }
}
