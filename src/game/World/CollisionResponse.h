#ifndef METEORSHIP_COLLISIONRESPONSE_H
#define METEORSHIP_COLLISIONRESPONSE_H

#include "engine/Events/Event.h"

namespace ms::engine {
    class World;
}

namespace ms::systems {
    // MeteorShip's resolver for engine::systems::CollisionSystem: pushes the pair apart
    // and stops them moving into each other (the ship gives way only to rocks; rocks
    // give way to nothing). Returns whether a position changed.
    [[nodiscard]] bool resolveCollision(engine::World& world, const engine::Event::CollisionDetected& event);
}

#endif //METEORSHIP_COLLISIONRESPONSE_H
