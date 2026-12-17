#ifndef METEORSHIP_ENTITYRECIPE_H
#define METEORSHIP_ENTITYRECIPE_H

#include <cstdint>
#include <limits>
#include <string>

#include <boost/json/value.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::engine::spatial {
    // What it takes to make an entity: a few dozen bytes instead of every component. A
    // recipe is how a chunk stores a common entity when it unloads (ChunkStore), what a
    // saved run keeps of every entity (ChunkRecord), and where a structure's plan puts
    // one of its pieces (StructurePiece). The engine only keeps recipes and hands them
    // back: which kinds there are, and what each keeps in `data`, is the game's
    // (MeteorShip: world::RecipeKind, game/World/ChunkContent.h).
    struct EntityRecipe {
        std::string kind;        // which of the game's ways to make it ("enemy", "body"...)
        std::string id;          // which one of its kind: a definition, a body kind...
        sf::Vector2f position;
        float rotation = 0.f;    // degrees
        sf::Vector2f velocity;   // px/s
        float spin = 0.f;        // degrees per second
        float scale = 1.f;       // its size
        std::uint64_t seed = 0;  // what its kind makes it from
        float life = std::numeric_limits<float>::infinity(); // seconds until it vanishes
        // anything else its kind keeps (the health it had left, what it is worth, what it
        // holds), written and read by the game; a number or null costs nothing extra
        boost::json::value data;
    };
}

#endif //METEORSHIP_ENTITYRECIPE_H
