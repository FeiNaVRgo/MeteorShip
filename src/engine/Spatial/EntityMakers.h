#ifndef METEORSHIP_ENTITYMAKERS_H
#define METEORSHIP_ENTITYMAKERS_H

// Every way a game makes the things in its world, by the kind a recipe names. Whatever
// makes a kind of thing registers it once; after that a script's spawn call, a structure's
// piece, a chunk loaded again and a saved run all make it through here, from an
// EntityRecipe. A new kind of thing is one add():
//
//   makers.add("mine", {.make = [this](const EntityRecipe& recipe) { return layMine(recipe); }});
//   const auto mine = makers.make({.kind = "mine", .id = "proximity", .position = where});
//
// The game owns one and provides it to its world (World::getServices). To be saved and
// made again, the entity also needs an ecs::Recipe of the same kind (engine/ECS/Recipe.h):
// the kind's name is what save files hold, so renaming one needs a migration.

#include <functional>
#include <string>
#include <string_view>

#include <boost/json/value.hpp>

#include "engine/Core/StringMap.h"
#include "engine/ECS/Entity.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Spatial/EntityRecipe.h"

namespace ms::engine::spatial {
    // How one kind of thing is made.
    struct EntityMaker {
        // a new entity from the recipe; NullEntity when it can't be made (a definition that
        // is gone)
        std::function<ecs::Entity(const EntityRecipe&)> make;
        // The `data` of a recipe that makes a saved entity again, for a kind that needs more
        // than its id, place, seed and size (what an item holds); empty: it needs none. The
        // saved components go back on the entity afterwards, so only what making it takes.
        std::function<boost::json::value(const saves::SavedEntity&)> dataOf;
    };

    class EntityMakers {
        core::StringMap<EntityMaker> makers;

    public:
        // Throws std::logic_error for a kind that is there already or has no name, and for
        // a maker without a make.
        void add(std::string kind, EntityMaker maker);
        [[nodiscard]] bool has(std::string_view kind) const { return makers.contains(kind); }

        // A new entity of the recipe's kind. NullEntity when its maker can't make it, or
        // (logged once) when nothing makes that kind.
        ecs::Entity make(const EntityRecipe& recipe) const;

        // The recipe that makes a saved entity again: its kind, id, seed and size, where and
        // how its saved Transform and Rigidbody had it, and its kind's data (dataOf).
        [[nodiscard]] EntityRecipe recipeOf(const saves::SavedEntity& saved) const;
    };
}

#endif //METEORSHIP_ENTITYMAKERS_H
