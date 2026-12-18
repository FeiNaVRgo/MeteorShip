#ifndef METEORSHIP_RECIPE_H
#define METEORSHIP_RECIPE_H

// How to make an entity again: which of the game's ways made it (its kind) and from what
// (a definition, a body kind), and the seed and size it was made with. Whatever makes the
// entity gives it one (MeteorShip: EntityFactory and makeBody); an entity without one (a
// shot, an effect) is never made again. Saving an entity (engine/Saves/SavedEntity.h)
// keeps its Recipe and its saved components; loading makes it from the Recipe, then puts
// the saved components back on top. An unloading chunk stores an entity that way, unless
// it has `keepWhole` (then it is stored whole in memory, and only saved runs on disk
// remake it).

#include <cstdint>
#include <string>

#include "engine/ECS/ComponentMark.h"

namespace ms::engine::ecs {
    struct MS_COMPONENT_WITH(.fields = LuaFields::None) Recipe {
        std::string kind;       // the game's way to make it ("enemy", "body"...)
        std::string id;         // which one of its kind: a definition, a body kind...
        std::uint64_t seed = 0; // what its kind made it from (a rock's outline)
        float scale = 1.f;      // its size, which its making depends on
        bool keepWhole = false; // an unloading chunk keeps it whole instead
    };
}

#endif //METEORSHIP_RECIPE_H
