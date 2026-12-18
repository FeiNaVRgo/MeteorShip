//
// Created by iformat on 6/4/26.
//

#ifndef METEORSHIP_RIGIDBODY_H
#define METEORSHIP_RIGIDBODY_H
#include <SFML/System/Vector2.hpp>
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::physics {
    struct MS_COMPONENT_WITH(.fields = LuaFields::AsWritten, .methods = true, .save = true) Rigidbody {
        sf::Vector2f velocity;      // px per second
        sf::Vector2f acceleration;  // px per second squared
        // velocity lost per second: velocity *= exp(-drag * dt). 0 = no drag
        float drag = 0.f;
        float spin = 0.f;           // degrees per second, turning the transform (a tumbling rock)
        // When steering, velocity turns toward desiredVelocity by at most
        // maxAcceleration px/s per second, so knockback shows and then fades.
        // AI sets this through steer() (Lua: ecs:steer(entity, velocity)) instead of
        // writing velocity, which would cancel knockback every step.
        bool steering = false;
        sf::Vector2f desiredVelocity;
        float maxAcceleration = 0.f;

        // AI movement: head for this velocity; MovementSystem blends into it at
        // maxAcceleration (or jumps to it when maxAcceleration is 0). The one way
        // C++ behavior nodes and Lua move an AI-driven body.
        void steer(const sf::Vector2f velocity) {
            steering = true;
            desiredVelocity = velocity;
        }

        // hand the body back to plain physics (velocity, drag, knockback)
        void stopSteering() { steering = false; }
    };
}

#endif //METEORSHIP_RIGIDBODY_H
