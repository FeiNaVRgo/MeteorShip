#ifndef METEORSHIP_PROJECTILESYSTEM_H
#define METEORSHIP_PROJECTILESYSTEM_H

#include <algorithm>
#include <vector>

#include "game/Combat/Projectile.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Combat/CombatEvents.h"
#include "game/Combat/ProjectileSpawner.h"

namespace ms::combat {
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
            ecs.view<Projectile>().each([this](const engine::ecs::Entity entity,
                                                           const Projectile& projectile) {
                if (!projectile.pendingRemoval && hasUpdateHook(projectile.modifierHooks)) {
                    updating.push_back({entity, projectile.modifierHooks});
                }
            });
            for (const auto& [entity, hooks] : updating) {
                // an earlier projectile's hook may have ended this one
                const auto* projectile = ecs.tryGetComponent<Projectile>(entity);
                const float pace = engine::ecs::paceOf(ecs, entity);
                if (!projectile || projectile->pendingRemoval || pace <= 0.f) continue;
                inventory::ModifierContext context{.world = world, .projectileEntity = entity, .deltaTime = deltaTime * pace};
                inventory::invokeHooks(hooks, &inventory::ProjectileModifierHook::onUpdate, context);
            }
            updating.clear();

            expired.clear();
            ecs.view<Projectile>().each([&](const engine::ecs::Entity entity, Projectile& projectile) {
                if (projectile.pendingRemoval) return;
                const auto& hooks = projectile.modifierHooks;
                const float passed = deltaTime * engine::ecs::paceOf(ecs, entity); // a slowed shot lives longer
                projectile.age += passed;
                projectile.lifeTime -= passed;
                bool timerElapsed = false;
                if (projectile.triggerType == inventory::TriggerType::Timer) {
                    projectile.timer -= passed;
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
                world.raise(ProjectileExpired{.entity = entity});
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
