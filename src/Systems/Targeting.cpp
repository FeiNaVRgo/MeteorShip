#include "Targeting.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

#include "Components/Enemy.h"
#include "ECS/World.h"
#include "Systems/Queries.h"
#include "Utility/Math.h"

namespace ms::systems {
    ecs::Entity nearestEnemy(World& world, const sf::Vector2f origin, const bool onScreenOnly) {
        auto& ecs = world.getECS();
        const auto visible = utility::visibleArea(world.getCamera());
        // on screen, the search can stop at the view's edges; off screen it goes as far
        // as the active chunks around the camera
        const auto area = onScreenOnly ? visible : world.getSpatialIndex().activeBounds();
        const float maxRadius = std::max({std::abs(origin.x - area.position.x),
                                          std::abs(origin.x - (area.position.x + area.size.x)),
                                          std::abs(origin.y - area.position.y),
                                          std::abs(origin.y - (area.position.y + area.size.y))});
        float radius = std::min(64.f, maxRadius);
        ecs::Entity closest = ecs::NullEntity;
        float closestDistanceSquared = std::numeric_limits<float>::max();
        std::unordered_set<ecs::Entity> checked;

        while (true) {
            for (const auto entity : world.getSpatialIndex().query(utility::centeredRect(origin, {radius * 2.f, radius * 2.f}))) {
                if (!checked.insert(entity).second || !ecs.hasComponent<components::Enemy>(entity)) continue;
                const auto position = positionOf(ecs, entity);
                if (!position || (onScreenOnly && !visible.contains(*position))) continue;
                if (const float distanceSquared = utility::squaredDistance(*position, origin);
                    distanceSquared < closestDistanceSquared) {
                    closestDistanceSquared = distanceSquared;
                    closest = entity;
                }
            }
            if (radius >= maxRadius || (closest != ecs::NullEntity && closestDistanceSquared <= radius * radius)) {
                return closest;
            }
            radius = std::min(maxRadius, radius * 2.f);
        }
    }
}
