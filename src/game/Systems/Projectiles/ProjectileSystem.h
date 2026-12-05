#ifndef METEORSHIP_PROJECTILESYSTEM_H
#define METEORSHIP_PROJECTILESYSTEM_H

#include <algorithm>
#include <vector>

#include "game/Components/Projectile.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Projectiles/ProjectileSpawner.h"

namespace ms::systems {
    // Runs projectiles' on_update hooks, ages them, and ends them when their life or
    // their trigger timer runs out (releasing the payload where the spell says so).
    class ProjectileSystem : public engine::ecs::System {
        using Hooks = inventory::SharedList<inventory::ProjectileModifierHook>;
        struct Updating {
            engine::ecs::Entity entity;
            Hooks hooks;
        };
        struct Expired {
            engine::ecs::Entity entity;
            Hooks hooks;
            bool releasePayload;
        };
        std::vector<Updating> updating;
        std::vector<Expired> expired;

        static bool hasUpdateHook(const Hooks& hooks) {
            return std::ranges::any_of(hooks, [](const inventory::ProjectileModifierHook& hook) {
                return static_cast<bool>(hook.onUpdate);
            });
        }

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();

            // on_update first, after a view that only collects: a hook may add or remove
            // projectiles, which must not happen while a view walks them (ECS audit, ECS2)
            updating.clear();
            ecs.view<components::Projectile>().each([this](const engine::ecs::Entity entity,
                                                           const components::Projectile& projectile) {
                if (!projectile.pendingRemoval && hasUpdateHook(projectile.modifierHooks)) {
                    updating.push_back({entity, projectile.modifierHooks});
                }
            });
            for (const auto& [entity, hooks] : updating) {
                // an earlier projectile's hook may have ended this one
                const auto* projectile = ecs.tryGetComponent<components::Projectile>(entity);
                if (!projectile || projectile->pendingRemoval) continue;
                inventory::ModifierContext context{.world = world, .projectileEntity = entity, .deltaTime = deltaTime};
                inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onUpdate, context);
            }
            updating.clear();

            expired.clear();
            ecs.view<components::Projectile>().each([&](const engine::ecs::Entity entity, components::Projectile& projectile) {
                if (projectile.pendingRemoval) return;
                const auto& hooks = projectile.modifierHooks;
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

        void reset() override {
            updating.clear();
            expired.clear();
        }
    };
}

#endif //METEORSHIP_PROJECTILESYSTEM_H
