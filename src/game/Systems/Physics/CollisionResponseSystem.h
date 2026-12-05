#ifndef METEORSHIP_COLLISIONRESPONSESYSTEM_H
#define METEORSHIP_COLLISIONRESPONSESYSTEM_H

#include "engine/ECS/ECS.h"
#include "engine/Events/Event.h"

namespace ms::systems {
    class CollisionResponseSystem : public engine::ecs::System {
    public:
        [[nodiscard]] bool resolveCollision(const engine::Event::CollisionDetected& event);
    };
}

#endif //METEORSHIP_COLLISIONRESPONSESYSTEM_H
