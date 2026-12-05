#ifndef METEORSHIP_CULLINGSYSTEM_H
#define METEORSHIP_CULLINGSYSTEM_H

#include <cmath>
#include <vector>

#include "engine/Components/BoundingBox.h"
#include "engine/Components/ChunkMember.h"
#include "game/Components/Enemy.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "engine/Utility/Math.h"

namespace ms::systems {
    // Deals with what is too far away to matter. Projectiles that left the active chunks
    // around the camera are removed. An enemy left far behind (Enemy::farDistance
    // screens from the camera centre, per axis) is brought back to just outside the
    // view, on the side it was on, so outrunning a wave doesn't skip it; one with
    // "when_far": "remove" is removed instead. Enemies in a chunk's keeping are left to
    // the chunks (ChunkMap), which save them where they are. Runs after SpatialIndexSystem.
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

            ecs.view<components::Projectile, engine::components::BoundingBox>().each(
                [&](const engine::ecs::Entity entity, const components::Projectile&, const engine::components::BoundingBox& box) {
                    if (!active.findIntersection(box.bounds)) world.queueRemoval(entity);
                });
            ecs.view<components::Enemy, engine::components::Transform>().each(
                [&](const engine::ecs::Entity entity, const components::Enemy& enemy, engine::components::Transform& transform) {
                    if (ecs.hasComponent<engine::components::ChunkMember>(entity)) return;
                    const auto offset = transform.getPosition() - camera.getCenter();
                    const auto far = camera.getSize() * enemy.farDistance;
                    if (std::abs(offset.x) <= far.x && std::abs(offset.y) <= far.y) return;
                    if (enemy.removeWhenFar) {
                        world.queueRemoval(entity);
                        despawned.push_back(entity);
                        return;
                    }
                    bringBack(ecs, entity, transform, camera, offset);
                    returned.push_back(entity);
                });
            // after the view, because effects add entities; "despawn" runs while it is still there
            for (const auto entity : returned) triggerAction(world, "return", entity);
            for (const auto entity : despawned) triggerAction(world, "despawn", entity);
        }

        void reset() override {
            returned.clear();
            despawned.clear();
        }

    private:
        // just outside the view in the direction it went, facing the middle, at rest
        static void bringBack(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, engine::components::Transform& transform,
                              const sf::View& camera, const sf::Vector2f offset) {
            if (offset == sf::Vector2f{}) return;
            const auto direction = offset.normalized();
            const auto half = camera.getSize() / 2.f + sf::Vector2f(ReturnMargin, ReturnMargin);
            transform.setPosition(camera.getCenter() + direction * engine::utility::distanceToRectEdge(direction, half));
            transform.setRotation(engine::utility::rotationFromDirection(-direction));
            if (auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(entity)) body->velocity = {};
        }
    };
}

#endif //METEORSHIP_CULLINGSYSTEM_H
