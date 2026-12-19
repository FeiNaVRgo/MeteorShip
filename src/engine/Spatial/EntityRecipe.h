#ifndef METEORSHIP_ENTITYRECIPE_H
#define METEORSHIP_ENTITYRECIPE_H

#include <cstdint>
#include <string>

#include <boost/json/value.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::engine::spatial {
    // What to make, and where and how, before there is any entity: what the game's
    // EntityMakers (EntityMakers.h) make things from. A structure's plan lays its pieces out
    // as these (StructurePiece, SectorMap.h). Which kinds there are, and what each keeps in
    // `data`, is the game's (MeteorShip: world::recipe_kind, game/World/Spawners.h). An entity
    // that exists carries its own ecs::Recipe instead; with its saved components
    // (engine/Saves/SavedEntity.h), EntityMakers::recipeOf turns that into one of these, which
    // is how chunks and saved runs make it again.
    struct EntityRecipe {
        std::string kind;        // which of the game's ways to make it ("enemy", "body"...)
        std::string id;          // which one of its kind: a definition, a body kind...
        sf::Vector2f position;
        float rotation = 0.f;    // degrees
        sf::Vector2f velocity;   // px/s
        float spin = 0.f;        // degrees per second
        float scale = 1.f;       // its size
        std::uint64_t seed = 0;  // what its kind makes it from
        // anything else its kind needs (what scrap is worth), read by the game
        boost::json::value data;
    };
}

#endif //METEORSHIP_ENTITYRECIPE_H
