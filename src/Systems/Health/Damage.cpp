#include "Damage.h"

#include "Components/Health.h"
#include "Components/Player.h"
#include "ECS/World.h"
#include "Systems/Drawing/Actions.h"
#include "Systems/Drawing/Effects.h"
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
        const bool isPlayer = ecs.hasComponent<components::Player>(target);
        const auto position = damage.position ? damage.position : positionOf(ecs, target);

        flashEntity(world, target);
        if (isPlayer) playSound(world, "player_hit", 0.8f);
        else playSound(world, "hit", 0.5f);
        triggerAction(world, "hit", target, position);
        if (damage.critical) triggerAction(world, "crit", target, position);
        return true;
    }
}
