#ifndef METEORSHIP_HITSYSTEM_H
#define METEORSHIP_HITSYSTEM_H

#include <vector>

#include "ECS/System.h"
#include "Systems/Spatial/BroadPhase.h"
#include "Systems/Spatial/Quadtree.h"

namespace ms::systems {
    // Reports a HitDetected event for every pair of entities whose hitboxes overlap.
    // (Pushing each other apart is CollisionSystem's job; this only says who touched.)
    class HitSystem : public ecs::System {
        // scratch buffers kept between steps
        std::vector<EntityBounds> boxes;
        std::vector<ecs::Entity> candidates;
        std::vector<EntityPair> pairs;

    public:
        void update(float deltaTime) override;
    };
}

#endif //METEORSHIP_HITSYSTEM_H
