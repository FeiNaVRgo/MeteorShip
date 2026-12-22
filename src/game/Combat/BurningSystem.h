#ifndef METEORSHIP_BURNINGSYSTEM_H
#define METEORSHIP_BURNINGSYSTEM_H

#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Combat/Burning.h"
#include "game/Combat/DealDamage.h"
#include "game/Combat/Health.h"

namespace ms::combat {
    // Deals what is on fire its hits (Burning.h) and puts it out after the last one. Runs before
    // HealthSystem, so what burns to death dies in the same step.
    class BurningSystem : public engine::ecs::System {
        struct Hit {
            engine::ecs::Entity entity;
            float amount;
            engine::ecs::Entity source;
        };
        std::vector<Hit> hits;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            hits.clear();
            ecs.view<Burning>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [this, deltaTime](const engine::ecs::Entity entity, Burning& burning) {
                    burning.untilNext -= deltaTime;
                    if (burning.untilNext > 0.f || burning.hitsLeft <= 0) return;
                    burning.untilNext += Burning::HitEvery;
                    --burning.hitsLeft;
                    hits.push_back({entity, burning.perSecond * Burning::HitEvery, burning.source});
                });
            // after the view, because damage runs effects and Lua, which add entities
            for (const auto& [entity, amount, source] : hits) {
                (void)dealDamage(world, entity, {.amount = amount, .source = source, .type = DamageType::Fire,
                                                 .effects = engine::core::Name("burn")});
                // Out after its last hit, unless a hook just lit it again. What burnt to death stays
                // on fire until it is removed: its killer's hooks can tell.
                const auto* burning = ecs.tryGetComponent<Burning>(entity);
                const auto* health = ecs.tryGetComponent<Health>(entity);
                if (burning && burning->hitsLeft <= 0 && !(health && health->isDepleted())) ecs.removeComponent<Burning>(entity);
            }
        }

        void reset() override { hits.clear(); }
    };
}

#endif //METEORSHIP_BURNINGSYSTEM_H
