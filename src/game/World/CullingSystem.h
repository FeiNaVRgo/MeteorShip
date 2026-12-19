#ifndef METEORSHIP_CULLINGSYSTEM_H
#define METEORSHIP_CULLINGSYSTEM_H

#include <cmath>
#include <vector>

#include "engine/Physics/BoundingBox.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Enemies/Enemy.h"
#include "game/Combat/Projectile.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/World/WorldEvents.h"
#include "engine/Core/Math.h"

namespace ms::world {
    // Deals with what is too far away to matter. Projectiles that left the active chunks
    // around the camera are removed. An enemy left far behind (Enemy::farDistance
    // screens from the camera centre, per axis) is brought back to just outside the
    // view, on the side it was on, so outrunning a wave doesn't skip it; one with
    // "when_far": "remove" is removed instead. Enemies that are chunk members are left to
    // the chunks (ChunkMap), which store them where they are. Runs after SpatialIndexSystem.
    class CullingSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> returned;
        std::vector<engine::ecs::Entity> despawned;

    public:
        // how far outside the view (px) a returned enemy reappears
        static constexpr float ReturnMargin = 48.f;

        void update(float) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            const auto active = world.getSpatialIndex().activeBounds();
            const auto& camera = world.getCamera();
            returned.clear();
            despawned.clear();

            ecs.view<combat::Projectile, engine::physics::BoundingBox>().each(
                [&](const engine::ecs::Entity entity, const combat::Projectile&, const engine::physics::BoundingBox& box) {
                    if (!active.findIntersection(box.bounds)) world.queueRemoval(entity);
                });
            ecs.view<enemies::Enemy, engine::ecs::Transform>().each(
                [&](const engine::ecs::Entity entity, const enemies::Enemy& enemy, engine::ecs::Transform& transform) {
                    if (ecs.hasComponent<engine::spatial::ChunkMember>(entity)) return;
                    const auto offset = transform.getPosition() - camera.getCenter();
                    const auto far_camera = camera.getSize() * enemy.farDistance;
                    if (std::abs(offset.x) <= far_camera.x && std::abs(offset.y) <= far_camera.y) return;
                    if (enemy.removeWhenFar) {
                        world.queueRemoval(entity);
                        despawned.push_back(entity);
                        return;
                    }
                    bringBack(ecs, entity, transform, camera, offset);
                    returned.push_back(entity);
                });
            // after the view, because effects add entities; "despawn" runs while it is still there
            for (const auto entity : returned) world.raise(EnemyReturned{.entity = entity});
            for (const auto entity : despawned) world.raise(EnemyDespawned{.entity = entity});
        }

        void reset() override {
            returned.clear();
            despawned.clear();
        }

    private:
        // just outside the view in the direction it went, facing the middle, at rest
        static void bringBack(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, engine::ecs::Transform& transform,
                              const sf::View& camera, const sf::Vector2f offset) {
            if (offset == sf::Vector2f{}) return;
            const auto direction = offset.normalized();
            const auto half = camera.getSize() / 2.f + sf::Vector2f(ReturnMargin, ReturnMargin);
            transform.setPosition(camera.getCenter() + direction * engine::core::distanceToRectEdge(direction, half));
            transform.setRotation(engine::core::rotationFromDirection(-direction));
            if (auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(entity)) body->velocity = {};
        }
    };
}

#endif //METEORSHIP_CULLINGSYSTEM_H
