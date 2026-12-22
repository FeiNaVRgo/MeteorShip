#ifndef METEORSHIP_BOLT_H
#define METEORSHIP_BOLT_H

// Lightning from one point to another, for the eye only: a jagged line with a white-hot middle
// that takes another way every few hundredths of a second, and is gone in a moment (spawnBolt; Lua:
// effects.bolt). What it does to whoever it hits is for whoever made it to say. BoltSystem runs it.

#include <cstdint>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/Entity.h"

namespace ms::engine {
    class World;
}

namespace ms::drawing {
    struct BoltLook {
        sf::Color color{255, 216, 74};
        float width = 5.f;     // px, its glow; the hot middle is a third of it
        float duration = 0.2f; // s
    };

    struct MS_COMPONENT Bolt {
        static constexpr float NewWayEvery = 0.05f; // s

        sf::Vector2f from;
        sf::Vector2f to;
        MS_LUA_HIDDEN BoltLook look;
        float timeLeft = 0.f;
        float untilNewWay = NewWayEvery;
        MS_LUA_HIDDEN std::uint32_t way = 0; // which way it takes now
    };

    // Triangles for a bolt between those two, around their middle. The same `way` is always the
    // same line; it starts and ends exactly at the two points.
    [[nodiscard]] sf::VertexArray boltShape(sf::Vector2f from, sf::Vector2f to, const BoltLook& look, std::uint32_t way);

    // A bolt that goes by itself, with a flash of its colour where it hits. NullEntity when there is
    // nothing to see of it.
    engine::ecs::Entity spawnBolt(engine::World& world, sf::Vector2f from, sf::Vector2f to, const BoltLook& look = {});
}

#endif //METEORSHIP_BOLT_H
