#include "game/Systems/Physics/HitSystem.h"

#include <algorithm>

#include "engine/Components/BoundingBox.h"
#include "engine/Components/Hitbox.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Systems/Physics/CollisionGeometry.h"

namespace ms::systems {
    namespace {
        bool hitboxesOverlap(const engine::components::Hitbox& first, const engine::components::Transform& firstTransform,
                             const engine::components::Hitbox& second, const engine::components::Transform& secondTransform) {
            return std::ranges::any_of(first.rectangles, [&](const engine::components::OBB2D& a) {
                const auto worldA = engine::systems::collision_geometry::transformOBB(a, firstTransform);
                return std::ranges::any_of(second.rectangles, [&](const engine::components::OBB2D& b) {
                    return engine::systems::collision_geometry::checkOBBIntersection2D(worldA,
                                                                      engine::systems::collision_geometry::transformOBB(b, secondTransform));
                });
            });
        }
    }

    void HitSystem::update(float) {
        auto& world = getWorld();
        auto& ecs = world.getECS();

        boxes.clear();
        ecs.view<engine::components::Hitbox, engine::components::BoundingBox, engine::components::Transform>().each(
            [this](const engine::ecs::Entity entity, const engine::components::Hitbox&, const engine::components::BoundingBox& box,
                   const engine::components::Transform&) { boxes.push_back({entity, box.bounds}); });

        engine::systems::overlappingPairs(world.getSpatialIndex(), boxes,
                         [&ecs](const engine::ecs::Entity other) { return ecs.hasComponent<engine::components::Hitbox>(other); },
                         candidates, pairs);

        for (const auto& [first, second] : pairs) {
            if (hitboxesOverlap(ecs.getComponent<engine::components::Hitbox>(first), ecs.getComponent<engine::components::Transform>(first),
                                ecs.getComponent<engine::components::Hitbox>(second),
                                ecs.getComponent<engine::components::Transform>(second))) {
                world.getEventDispatcher().push(engine::Event::HitDetected{.first = first, .second = second});
            }
        }
    }
}
