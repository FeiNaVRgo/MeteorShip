#ifndef METEORSHIP_SPATIALINDEXSYSTEM_H
#define METEORSHIP_SPATIALINDEXSYSTEM_H

#include <vector>

#include "engine/Components/BoundingBox.h"
#include "engine/Components/ChunkMember.h"
#include "engine/Components/CollisionShape.h"
#include "engine/Components/Hitbox.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Utility/Math.h"

namespace ms::engine::systems {
    // Every step: makes the chunks of the active ring around the camera the indexed ones
    // (ChunkRings::active chunks past the ones the view reaches into, see ChunkMap), along
    // with the chunk groups that ring wakes (ChunkMap::activeSpan), so the indexed area
    // follows the player; refreshes the BoundingBox of everything awake from the entity's
    // collision outline and hitboxes (or its own size when it has neither); and puts each
    // such entity in the quadtrees of the active chunks it reaches. Dormant entities are
    // left out: they don't move, and nothing should bump into them. Physics, hits and turret
    // targeting only see entities in active chunks, and projectiles that leave them are
    // removed (CullingSystem).
    class SpatialIndexSystem : public ecs::System {
        // one entity's corner points at a time, reused instead of allocated per entity
        std::vector<sf::Vector2f> points;

    public:
        void update(float) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            auto& index = world.getSpatialIndex();
            const auto view = index.grid().rangeOf(utility::visibleArea(world.getCamera()));
            const auto& chunks = world.getChunks();
            index.activate(chunks.activeRangeFor(view).merged(chunks.activeSpan()));

            ecs.view<components::BoundingBox, components::Transform>(ecs::exclude<components::Dormant>).each(
                [&](const ecs::Entity entity, components::BoundingBox& boundingBox, const components::Transform& transform) {
                    const auto& matrix = transform.getTransform();
                    points.clear();
                    const auto add = [&](const sf::Vector2f local) { points.push_back(matrix.transformPoint(local)); };

                    if (const auto* shape = ecs.tryGetComponent<components::CollisionShape>(entity)) {
                        for (const auto vertex : shape->getVertices()) add(vertex);
                    }
                    if (const auto* hitbox = ecs.tryGetComponent<components::Hitbox>(entity)) {
                        for (const auto& rectangle : hitbox->rectangles) {
                            for (const auto corner : rectangle.corners()) add(corner);
                        }
                    }
                    if (points.empty()) {
                        for (const auto corner : components::OBB2D(sf::FloatRect(-boundingBox.bounds.size / 2.f,
                                                                                 boundingBox.bounds.size)).corners()) {
                            add(corner);
                        }
                    }

                    boundingBox.bounds = utility::boundsOf(points);
                    index.insertNew(entity, boundingBox.bounds);
                });
        }
    };
}

#endif //METEORSHIP_SPATIALINDEXSYSTEM_H
