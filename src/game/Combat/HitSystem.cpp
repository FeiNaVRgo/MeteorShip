#include "game/Combat/HitSystem.h"
#include "game/Combat/CombatEvents.h"

#include <algorithm>

#include "engine/Physics/BoundingBox.h"
#include "engine/Physics/Hitbox.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Physics/CollisionGeometry.h"

namespace ms::combat {
    namespace {
        bool hitboxesOverlap(const engine::physics::Hitbox& first, const engine::ecs::Transform& firstTransform,
                             const engine::physics::Hitbox& second, const engine::ecs::Transform& secondTransform) {
            return std::ranges::any_of(first.rectangles, [&](const engine::physics::OBB2D& a) {
                const auto worldA = engine::physics::collision_geometry::transformOBB(a, firstTransform);
                return std::ranges::any_of(second.rectangles, [&](const engine::physics::OBB2D& b) {
                    return engine::physics::collision_geometry::checkOBBIntersection2D(worldA,
                                                                      engine::physics::collision_geometry::transformOBB(b, secondTransform));
                });
            });
        }
    }

    void HitSystem::update(float) {
        auto& world = getWorld();
        auto& ecs = world.getECS();

        boxes.clear();
        ecs.view<engine::physics::Hitbox, engine::physics::BoundingBox, engine::ecs::Transform>().each(
            [this](const engine::ecs::Entity entity, const engine::physics::Hitbox&, const engine::physics::BoundingBox& box,
                   const engine::ecs::Transform&) { boxes.push_back({entity, box.bounds}); });

        engine::spatial::overlappingPairs(world.getSpatialIndex(), boxes,
                         [&ecs](const engine::ecs::Entity other) { return ecs.hasComponent<engine::physics::Hitbox>(other); },
                         candidates, pairs);

        for (const auto& [first, second] : pairs) {
            if (hitboxesOverlap(ecs.getComponent<engine::physics::Hitbox>(first), ecs.getComponent<engine::ecs::Transform>(first),
                                ecs.getComponent<engine::physics::Hitbox>(second),
                                ecs.getComponent<engine::ecs::Transform>(second))) {
                world.getEventDispatcher().push(combat::HitDetected{.first = first, .second = second});
            }
        }
    }
}
