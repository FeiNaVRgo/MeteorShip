//
// Created by iformat on 6/4/26.
//

#ifndef METEORSHIP_SPATIALHASH_H
#define METEORSHIP_SPATIALHASH_H

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "Quadtree.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Enemy.h"
#include "Components/Hitbox.h"
#include "Components/Projectile.h"
#include "Components/Transform.h"
#include "Events/EventDispatcher.h"

namespace ms::systems {
    class SpatialHash : public ecs::System {
        // one entity's corner points at a time, reused instead of allocated per entity
        std::vector<sf::Vector2f> points;

    public:
        // How far past the camera's edges, in screen sizes, entities stay indexed.
        // Physics, hits and turret targeting only see entities inside this band,
        // and projectiles that leave it are removed.
        static constexpr float ActiveMarginInScreens = 1.f;
        // Enemies whose centre is farther than this many screens from the camera
        // centre are removed (measured per axis, in screen widths / heights).
        static constexpr float EnemyDespawnDistanceInScreens = 5.f;

        void update(float deltaTime) override {
            auto& world = getWorld();
            auto& entityManager = world.getECS();

            // rebuilt from scratch every step around the camera, so the indexed area
            // follows the player instead of staying fixed to the startup window
            const auto& camera = world.getCamera();
            const auto activeSize = camera.getSize() * (1.f + 2.f * ActiveMarginInScreens);
            world.getQuadtree().reset({camera.getCenter() - activeSize / 2.f, activeSize});
            const auto cameraCenter = camera.getCenter();
            const auto despawnHalfSize = camera.getSize() * EnemyDespawnDistanceInScreens;

            entityManager.view<components::BoundingBox, components::Transform>().each(
                [this, cameraCenter, despawnHalfSize](const ecs::Entity entity,
                       components::BoundingBox& boundingBox,
                       const components::Transform& transform) {
                    auto& entityManager = getWorld().getECS();
                    points.clear();
                    const auto& matrix = transform.getTransform();
                    const auto transformPoint = [&matrix, this](const sf::Vector2f point) {
                        points.push_back(matrix.transformPoint(point));
                    };

                    if (entityManager.hasComponent<components::CollisionShape>(entity)) {
                        for (const auto point :
                             entityManager.getComponent<components::CollisionShape>(entity)
                                 .getVertices()) {
                            transformPoint(point);
                        }
                    }
                    if (entityManager.hasComponent<components::Hitbox>(entity)) {
                        const auto& hitbox =
                            entityManager.getComponent<components::Hitbox>(entity);
                        for (const auto& rectangle : hitbox.rectangles) {
                            for (const float xSign : {-1.f, 1.f}) {
                                for (const float ySign : {-1.f, 1.f}) {
                                    transformPoint(
                                        rectangle.center +
                                        rectangle.axes[0] * (rectangle.extents.x * xSign) +
                                        rectangle.axes[1] * (rectangle.extents.y * ySign));
                                }
                            }
                        }
                    }
                    if (points.empty()) {
                        const auto halfSize = boundingBox.bounds.size / 2.f;
                        transformPoint({-halfSize.x, -halfSize.y});
                        transformPoint({halfSize.x, -halfSize.y});
                        transformPoint({halfSize.x, halfSize.y});
                        transformPoint({-halfSize.x, halfSize.y});
                    }

                    sf::Vector2f minimum(
                        std::numeric_limits<float>::max(),
                        std::numeric_limits<float>::max());
                    sf::Vector2f maximum(
                        std::numeric_limits<float>::lowest(),
                        std::numeric_limits<float>::lowest());
                    for (const auto point : points) {
                        minimum.x = std::min(minimum.x, point.x);
                        minimum.y = std::min(minimum.y, point.y);
                        maximum.x = std::max(maximum.x, point.x);
                        maximum.y = std::max(maximum.y, point.y);
                    }
                    boundingBox.bounds = {minimum, maximum - minimum};

                    auto& world = getWorld();
                    auto& quadtree = world.getQuadtree();
                    quadtree.insertNew(entity, boundingBox.bounds);
                    // only projectiles are culled; ships, enemies and anything else
                    // keep existing when they are far from the camera
                    if (entityManager.hasComponent<components::Projectile>(entity) &&
                        !quadtree.worldBounds.findIntersection(boundingBox.bounds)) {
                        world.getEventDispatcher().push(Event::RemoveEntity(entity));
                    } else if (entityManager.hasComponent<components::Enemy>(entity)) {
                        // enemies left far behind are despawned; the wave system spawns new ones
                        const auto offset = transform.getPosition() - cameraCenter;
                        if (std::abs(offset.x) > despawnHalfSize.x ||
                            std::abs(offset.y) > despawnHalfSize.y) {
                            world.getEventDispatcher().push(Event::RemoveEntity(entity));
                        }
                    }
                });
        }
    };
}

#endif //METEORSHIP_SPATIALHASH_H
