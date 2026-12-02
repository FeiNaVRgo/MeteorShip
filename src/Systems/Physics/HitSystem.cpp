#include "HitSystem.h"

#include <algorithm>

#include "Components/BoundingBox.h"
#include "Components/Hitbox.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Systems/Physics/CollisionGeometry.h"

namespace ms::systems {
    namespace {
        bool hitboxesOverlap(const components::Hitbox& first, const components::Transform& firstTransform,
                             const components::Hitbox& second, const components::Transform& secondTransform) {
            return std::ranges::any_of(first.rectangles, [&](const components::OBB2D& a) {
                const auto worldA = collision_geometry::transformOBB(a, firstTransform);
                return std::ranges::any_of(second.rectangles, [&](const components::OBB2D& b) {
                    return collision_geometry::checkOBBIntersection2D(worldA,
                                                                      collision_geometry::transformOBB(b, secondTransform));
                });
            });
        }
    }

    void HitSystem::update(float) {
        auto& world = getWorld();
        auto& ecs = world.getECS();

        boxes.clear();
        ecs.view<components::Hitbox, components::BoundingBox, components::Transform>().each(
            [this](const ecs::Entity entity, const components::Hitbox&, const components::BoundingBox& box,
                   const components::Transform&) { boxes.push_back({entity, box.bounds}); });

        overlappingPairs(world.getSpatialIndex(), boxes,
                         [&ecs](const ecs::Entity other) { return ecs.hasComponent<components::Hitbox>(other); },
                         candidates, pairs);

        for (const auto& [first, second] : pairs) {
            if (hitboxesOverlap(ecs.getComponent<components::Hitbox>(first), ecs.getComponent<components::Transform>(first),
                                ecs.getComponent<components::Hitbox>(second),
                                ecs.getComponent<components::Transform>(second))) {
                world.getEventDispatcher().push(Event::HitDetected{.first = first, .second = second});
            }
        }
    }
}
