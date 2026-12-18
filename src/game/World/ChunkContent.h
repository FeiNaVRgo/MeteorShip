#ifndef METEORSHIP_CHUNKCONTENT_H
#define METEORSHIP_CHUNKCONTENT_H

#include <cstdint>
#include <functional>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "game/Content/Definitions.h"
#include "engine/ECS/Entity.h"
#include "engine/Scripting/LuaMarks.h"
#include "engine/Spatial/ChunkHooks.h"
#include "engine/Core/Random.h"

namespace ms::engine {
    class World;
}
namespace ms::engine::scripting {
    class ScriptManager;
}
namespace ms::world {
    // The kinds of thing the game stores as an EntityRecipe and makes again (a recipe's
    // `kind`, by snake_case name: "enemy", "scrap", "body", "item"), and what each keeps in
    // its `data`:
    //   Enemy, Body  the health it had left (null when it has no Health)
    //   Scrap        what it is worth
    //   Item         what it holds, as a saves::ItemSave
    // Structure pieces use Body, Enemy and Scrap the same way. A saved run stores a kind
    // as its number here, so a new kind only ever goes at the end.
    enum class RecipeKind : std::uint8_t { Enemy, Scrap, Body, Item };

    [[nodiscard]] std::string recipeKindName(RecipeKind kind);
    // the kind a recipe names; nullopt for one this build doesn't know
    [[nodiscard]] std::optional<RecipeKind> recipeKindOf(std::string_view name);

    // What a chunk generator's Lua function gets (Lua: ChunkContext, see
    // CUSTOM_ENTITIES.md). It only works during that call: spawning or adding members
    // through it later (Lua: chunk:add_member) raises a Lua error.
    struct ChunkContext {
        engine::World* world = nullptr;
        MS_LUA_HIDDEN engine::spatial::ChunkCoord coord; // Lua: chunk.x, chunk.y
        sf::FloatRect bounds;
        std::string generator;
        int distance = 0; // chunks from where the run started
        MS_LUA_HIDDEN bool open = true;

        // makes the entity a member of the chunk (ChunkMap::addMember) and returns it
        // (Lua: chunk:add_member). Throws once the call is over.
        engine::ecs::Entity addMember(engine::ecs::Entity entity) const;
        // throws std::runtime_error when the generation call is over
        void checkOpen(const char* what) const;
    };

    // What a structure's plan function gets (Lua: StructurePlan, see CUSTOM_ENTITIES.md):
    // the structure being laid out, to add pieces to. Like ChunkContext, only during the call.
    struct StructurePlan {
        MS_LUA_HIDDEN engine::spatial::Structure* structure = nullptr; // Lua: plan.id, center, distance, piece_count
        float reach = 0.f; // px around the centre that pieces surely fit in
        MS_LUA_HIDDEN bool open = true;

        // throws std::runtime_error when the plan call is over
        void checkOpen(const char* what) const;
        void add(engine::spatial::StructurePiece piece) const;
    };

    // What fills MeteorShip's chunks, as the hooks the engine's ChunkStreamingSystem calls
    // (engine/Spatial/ChunkHooks.h):
    //  - planSector: from the sector's own seed, puts a structure's centre somewhere in
    //    the sector, picks one of the structures that fit that centre's distance from the
    //    start (pickByWeight), and calls its Lua plan function in the sector's own random
    //    stream;
    //  - generate: a chunk a structure covers gets the pieces of that structure that lie
    //    in it. Any other picks one of the generators that fit its distance from the
    //    start, from its own seed, and runs that generator's Lua function in the chunk's
    //    own random stream. The same run seed therefore makes the same world, whatever
    //    order the player visits it in;
    //  - describe / make: when a chunk unloads, enemies, bodies (unless their kind says
    //    keep_whole) and lying scrap are stored as recipes (describeForUnload) and made
    //    again when it loads; everything else is stored whole.
    // makeItem makes the pickup an Item recipe (a saved run's) holds, or NullEntity.
    [[nodiscard]] engine::spatial::ChunkHooks chunkHooks(
        engine::World& world, engine::scripting::ScriptManager& scripts,
        const std::vector<content::ChunkGeneratorDefinition>& generators,
        const std::vector<content::StructureDefinition>& structures,
        std::function<engine::ecs::Entity(const engine::spatial::EntityRecipe&)> makeItem = {});

    // The recipe an unloading chunk stores an entity as: for an enemy or a body (from its
    // definition or kind, with where it was, how it moved and the health it had left; a
    // body also its scale and seed) or for scrap lying until collected; nullopt for
    // anything else, which is stored whole. What a recipe leaves out (Lua state, a tree
    // halfway through, status effects) starts over when the enemy is made again, as it
    // would for a new one, and its on_spawn runs again.
    [[nodiscard]] std::optional<engine::spatial::EntityRecipe> describeForUnload(engine::ecs::ECS& ecs,
                                                                                 engine::ecs::Entity entity);

    // The generator (or structure) something this far from the start gets, drawn from
    // `random` by weight among those that fit (nullptr when none fits).
    template<std::ranges::forward_range Definitions>
    const std::ranges::range_value_t<Definitions>* pickByWeight(const Definitions& definitions, const int distance,
                                                                engine::core::Random& random) {
        float total = 0.f;
        for (const auto& definition : definitions) {
            if (definition.fits(distance)) total += definition.weight;
        }
        if (total <= 0.f) return nullptr;
        float roll = random.uniform(0.f, total);
        const std::ranges::range_value_t<Definitions>* last = nullptr;
        for (const auto& definition : definitions) {
            if (!definition.fits(distance)) continue;
            if (roll < definition.weight) return &definition;
            roll -= definition.weight;
            last = &definition;
        }
        return last; // only reached through rounding
    }
}

#endif //METEORSHIP_CHUNKCONTENT_H
