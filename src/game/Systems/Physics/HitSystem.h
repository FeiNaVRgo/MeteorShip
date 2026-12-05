#ifndef METEORSHIP_HITSYSTEM_H
#define METEORSHIP_HITSYSTEM_H

#include <vector>

#include "engine/ECS/System.h"
#include "engine/Systems/Spatial/BroadPhase.h"
#include "engine/Systems/Spatial/Quadtree.h"

namespace ms::systems {
    // Reports a HitDetected event for every pair of entities whose hitboxes overlap.
    // (Pushing each other apart is CollisionSystem's job; this only says who touched.)
    class HitSystem : public engine::ecs::System {
        // scratch buffers kept between steps
        std::vector<engine::systems::EntityBounds> boxes;
        std::vector<engine::ecs::Entity> candidates;
        std::vector<engine::systems::EntityPair> pairs;

    public:
        void update(float deltaTime) override;
    };
}

#endif //METEORSHIP_HITSYSTEM_H
