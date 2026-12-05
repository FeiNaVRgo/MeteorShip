#ifndef METEORSHIP_OBSTACLE_H
#define METEORSHIP_OBSTACLE_H

#include <cstdint>
#include <string>

#include <SFML/System/Vector2.hpp>

namespace ms::engine::components {
    // Something solid lying in space that is on nobody's side: an asteroid, a wreck
    // (assets/entities/obstacles, made by EntityFactory::createObstacle). Ships and enemies
    // bump off it without moving it, and shots from both sides hit it. One with health
    // breaks up when it runs out, dropping its scrap and the pieces it splits into.
    struct Obstacle {
        std::string definitionId;
        float scale = 1.f;      // its size against the definition's radius
        std::uint64_t seed = 0; // its outline was drawn from this, so it can be drawn again
    };

    // How an obstacle is placed when it is made (world:spawn_obstacle's options).
    struct ObstaclePlacement {
        float scale = 1.f;
        float rotation = 0.f;   // degrees
        sf::Vector2f velocity;  // px/s, drifting
        float spin = 0.f;       // degrees per second
        std::uint64_t seed = 0; // the outline; 0 picks one from the current random stream
    };
}

#endif //METEORSHIP_OBSTACLE_H
