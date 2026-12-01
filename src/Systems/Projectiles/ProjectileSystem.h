#ifndef METEORSHIP_PROJECTILESYSTEM_H
#define METEORSHIP_PROJECTILESYSTEM_H

#include <vector>

#include "Components/Projectile.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Systems/Drawing/Actions.h"
#include "Systems/Projectiles/ProjectileSpawner.h"

namespace ms::systems {
    // Ages projectiles, runs their on_update hooks, and ends them when their life or
    // their trigger timer runs out (releasing the payload where the spell says so).
    class ProjectileSystem : public ecs::System {
        struct Expired {
            ecs::Entity entity;
            inventory::SharedList<inventory::ProjectileModifierHook> hooks;
            bool releasePayload;
        };
        std::vector<Expired> expired;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            expired.clear();
            ecs.view<components::Projectile>().each([&](const ecs::Entity entity, components::Projectile& projectile) {
                if (projectile.pendingRemoval) return;
                // a copy of the shared list (one pointer), so a hook that adds
                // entities can't pull the component out from under the loop
                const auto hooks = projectile.modifierHooks;
                inventory::ModifierContext context{.world = world, .projectileEntity = entity, .deltaTime = deltaTime};
                inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onUpdate, context);

                projectile.age += deltaTime;
                projectile.lifeTime -= deltaTime;
                bool timerElapsed = false;
                if (projectile.triggerType == inventory::TriggerType::Timer) {
                    projectile.timer -= deltaTime;
                    timerElapsed = projectile.timer <= 0.f;
                }
                if (timerElapsed || projectile.lifeTime <= 0.f) {
                    projectile.pendingRemoval = true;
                    expired.push_back({entity, hooks,
                                       timerElapsed || projectile.triggerType == inventory::TriggerType::Expiration});
                }
            });

            // after the view, because releasing a payload creates projectiles
            for (const auto& [entity, hooks, releasePayload] : expired) {
                if (!ecs.isEntityAlive(entity)) continue;
                // its life or timer ran out (a fizzle, a fade)
                triggerAction(world, "expire", entity);
                if (!ecs.isEntityAlive(entity)) continue;
                if (releasePayload) releaseProjectilePayload(world, entity);
                inventory::ModifierContext context{.world = world, .projectileEntity = entity, .deltaTime = deltaTime};
                inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onDeath, context);
                if (ecs.isEntityAlive(entity)) world.queueRemoval(entity);
            }
        }

        void reset() override { expired.clear(); }
    };
}

#endif //METEORSHIP_PROJECTILESYSTEM_H
