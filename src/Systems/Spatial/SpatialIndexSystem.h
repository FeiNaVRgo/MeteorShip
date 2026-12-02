#ifndef METEORSHIP_SPATIALINDEXSYSTEM_H
#define METEORSHIP_SPATIALINDEXSYSTEM_H

#include <vector>

#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Hitbox.h"
#include "Components/Transform.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Utility/Math.h"

namespace ms::systems {
    // Every step: makes the chunks around the camera the active ones (see SpatialIndex),
    // so the indexed area follows the player, refreshes every BoundingBox from the
    // entity's collision outline and hitboxes (or its own size when it has neither), and
    // puts each entity in the quadtrees of the active chunks it reaches.
    class SpatialIndexSystem : public ecs::System {
        // one entity's corner points at a time, reused instead of allocated per entity
        std::vector<sf::Vector2f> points;

    public:
        // How many chunks past the ones the view reaches into stay active, on every
        // side. Physics, hits and turret targeting only see entities in active chunks,
        // and projectiles that leave them are removed (CullingSystem).
        static constexpr int ActiveMarginInChunks = 1;

        void update(float) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            auto& index = world.getSpatialIndex();
            const auto view = utility::visibleArea(world.getCamera());
            index.activate(index.grid().rangeOf(view).grown(ActiveMarginInChunks));

            ecs.view<components::BoundingBox, components::Transform>().each(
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
