#ifndef METEORSHIP_CULLINGSYSTEM_H
#define METEORSHIP_CULLINGSYSTEM_H

#include <cmath>

#include "Components/BoundingBox.h"
#include "Components/Enemy.h"
#include "Components/Projectile.h"
#include "Components/Transform.h"
#include "ECS/System.h"
#include "ECS/World.h"

namespace ms::systems {
    // Removes what is too far away to matter: projectiles that left the indexed area
    // around the camera, and enemies left far behind (the waves spawn new ones).
    // Ships and anything else are kept. Runs after SpatialIndexSystem.
    class CullingSystem : public ecs::System {
    public:
        // Enemies whose centre is farther than this many screens from the camera
        // centre are removed (measured per axis, in screen widths / heights).
        static constexpr float EnemyDespawnDistanceInScreens = 5.f;

        void update(float) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            const auto& indexed = world.getQuadtree().worldBounds;
            const auto& camera = world.getCamera();
            const auto despawnHalfSize = camera.getSize() * EnemyDespawnDistanceInScreens;

            ecs.view<components::Projectile, components::BoundingBox>().each(
                [&](const ecs::Entity entity, const components::Projectile&, const components::BoundingBox& box) {
                    if (!indexed.findIntersection(box.bounds)) world.queueRemoval(entity);
                });
            ecs.view<components::Enemy, components::Transform>().each(
                [&](const ecs::Entity entity, const components::Enemy&, const components::Transform& transform) {
                    const auto offset = transform.getPosition() - camera.getCenter();
                    if (std::abs(offset.x) > despawnHalfSize.x || std::abs(offset.y) > despawnHalfSize.y) {
                        world.queueRemoval(entity);
                    }
                });
        }
    };
}

#endif //METEORSHIP_CULLINGSYSTEM_H
