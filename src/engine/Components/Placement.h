#ifndef METEORSHIP_PLACEMENT_H
#define METEORSHIP_PLACEMENT_H

#include <cstdint>

#include <SFML/System/Vector2.hpp>

namespace ms::engine::components {
    // How a body (components::Body) is placed when it is made: world:spawn_body's options,
    // a structure's pieces, a recipe made again.
    struct Placement {
        float scale = 1.f;
        float rotation = 0.f;   // degrees
        sf::Vector2f velocity;  // px/s, drifting
        float spin = 0.f;       // degrees per second
        // its kind's make function runs with the random stream seeded from this, so the
        // same seed makes the same body (a rock's outline, a black hole's swirls); 0 picks
        // one from the current random stream
        std::uint64_t seed = 0;
    };
}

#endif //METEORSHIP_PLACEMENT_H
