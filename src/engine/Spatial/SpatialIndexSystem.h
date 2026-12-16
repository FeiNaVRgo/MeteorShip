#ifndef METEORSHIP_SPATIALINDEXSYSTEM_H
#define METEORSHIP_SPATIALINDEXSYSTEM_H

#include <vector>

#include "engine/Physics/BoundingBox.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/Physics/CollisionShape.h"
#include "engine/Physics/Hitbox.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"

namespace ms::engine::spatial {
    // Every step: makes the chunks ChunkStreamingSystem woke the indexed ones (the active
    // ring around the camera and the chunk groups it touches, ChunkMap::activeSpan), so
    // the indexed area follows the player; refreshes the BoundingBox of everything awake
    // from the entity's collision outline and hitboxes (or its own size when it has
    // neither); and puts each such entity in the quadtrees of the active chunks it reaches.
    // Dormant entities are left out: they don't move, and nothing should bump into them.
    // Physics, hits and turret targeting only see entities in active chunks, and
    // projectiles that leave them are removed (CullingSystem).
    class SpatialIndexSystem : public ecs::System {
        // one entity's corner points at a time, reused instead of allocated per entity
        std::vector<sf::Vector2f> points;

    public:
        void update(float) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            auto& index = world.getSpatialIndex();
            const auto& chunks = world.getChunks();
            if (chunks.viewRange().empty()) {
                log::writeOnce<log::Level::Warn>(
                    "spatial index before chunks",
                    "SpatialIndexSystem ran before the chunks were streamed, so nothing is indexed; "
                    "register ChunkStreamingSystem before it");
            }
            index.activate(chunks.activeSpan());

            ecs.view<physics::BoundingBox, ecs::Transform>(ecs::exclude<Dormant>).each(
                [&](const ecs::Entity entity, physics::BoundingBox& boundingBox, const ecs::Transform& transform) {
                    const auto& matrix = transform.getTransform();
                    points.clear();
                    const auto add = [&](const sf::Vector2f local) { points.push_back(matrix.transformPoint(local)); };

                    if (const auto* shape = ecs.tryGetComponent<physics::CollisionShape>(entity)) {
                        for (const auto vertex : shape->getVertices()) add(vertex);
                    }
                    if (const auto* hitbox = ecs.tryGetComponent<physics::Hitbox>(entity)) {
                        for (const auto& rectangle : hitbox->rectangles) {
                            for (const auto corner : rectangle.corners()) add(corner);
                        }
                    }
                    if (points.empty()) {
                        for (const auto corner : physics::OBB2D(sf::FloatRect(-boundingBox.bounds.size / 2.f,
                                                                                 boundingBox.bounds.size)).corners()) {
                            add(corner);
                        }
                    }

                    boundingBox.bounds = core::boundsOf(points);
                    index.insertNew(entity, boundingBox.bounds);
                });
        }
    };
}

#endif //METEORSHIP_SPATIALINDEXSYSTEM_H
