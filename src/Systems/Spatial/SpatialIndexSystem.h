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
    // Rebuilds the world's quadtree every step around the camera, so the indexed area
    // follows the player, and refreshes every BoundingBox from the entity's collision
    // outline and hitboxes (or its own size when it has neither).
    class SpatialIndexSystem : public ecs::System {
        // one entity's corner points at a time, reused instead of allocated per entity
        std::vector<sf::Vector2f> points;

    public:
        // How far past the camera's edges, in screen sizes, entities stay indexed.
        // Physics, hits and turret targeting only see entities inside this band.
        static constexpr float ActiveMarginInScreens = 1.f;

        void update(float) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            auto& quadtree = world.getQuadtree();
            const auto& camera = world.getCamera();
            quadtree.reset(utility::centeredRect(camera.getCenter(), camera.getSize() * (1.f + 2.f * ActiveMarginInScreens)));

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
                    quadtree.insertNew(entity, boundingBox.bounds);
                });
        }
    };
}

#endif //METEORSHIP_SPATIALINDEXSYSTEM_H
