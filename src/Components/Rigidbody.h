//
// Created by iformat on 6/4/26.
//

#ifndef METEORSHIP_RIGIDBODY_H
#define METEORSHIP_RIGIDBODY_H
#include <SFML/System/Vector2.hpp>

namespace ms::components {
    struct Rigidbody {
        sf::Vector2f velocity;      // px per second
        sf::Vector2f acceleration;  // px per second squared
        // velocity lost per second: velocity *= exp(-drag * dt). 0 = no drag
        float drag = 0.f;
        // When steering, velocity turns toward desiredVelocity by at most
        // maxAcceleration px/s per second, so knockback shows and then fades.
        // AI sets this through ecs:steer(entity, velocity) instead of writing velocity.
        bool steering = false;
        sf::Vector2f desiredVelocity;
        float maxAcceleration = 0.f;
    };
}

#endif //METEORSHIP_RIGIDBODY_H
