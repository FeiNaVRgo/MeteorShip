#ifndef METEORSHIP_CHUNKSTORE_H
#define METEORSHIP_CHUNKSTORE_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include <boost/json/value.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ECS.h"
#include "engine/Spatial/ChunkGrid.h"

namespace ms::engine::spatial {
    // A common entity kept as what it takes to make it again, instead of whole: a few
    // dozen bytes instead of every component. Also what a saved run keeps of every entity
    // (ChunkRecord). The engine only keeps recipes and hands them back: which kinds there
    // are, and what each keeps in `data`, is the game's (MeteorShip: world::RecipeKind,
    // game/World/ChunkSystem.h).
    struct EntityRecipe {
        std::string kind;        // which of the game's ways to make it again ("enemy", "body"...)
        std::string id;          // which one of its kind: a definition, a body kind...
        sf::Vector2f position;
        float rotation = 0.f;    // degrees
        sf::Vector2f velocity;   // px/s
        float spin = 0.f;        // degrees per second
        float scale = 1.f;       // its size
        std::uint64_t seed = 0;  // what its kind made it from
        float life = std::numeric_limits<float>::infinity(); // seconds until it vanishes
        // anything else its kind keeps (the health it had left, what it is worth, what it
        // holds), written and read by the game; a number or null costs nothing extra
        boost::json::value data;
    };

    // The recipe for an entity, or nullopt when there is none
    using DescribeEntity = std::function<std::optional<EntityRecipe>(ecs::ECS&, ecs::Entity)>;

    // A filled chunk as a saved run keeps it on disk: the generator that filled it and
    // everything in it as recipes.
    struct ChunkRecord {
        ChunkCoord coord;
        std::string generator;
        std::vector<EntityRecipe> recipes;
    };

    // Which entities an unloading chunk keeps as recipes, and how to make them again.
    // describe() gives the recipe for an entity that can be made again from one (nullopt
    // keeps it whole); make() makes it, NullEntity when it can't any more (an enemy
    // definition that is gone). `index` counts the recipes in the chunk, for a random
    // stream per entity. Without them every entity is kept whole.
    struct ChunkRecipes {
        DescribeEntity describe;
        std::function<ecs::Entity(const EntityRecipe&, ChunkCoord, std::size_t index)> make;
    };

    // The unloaded chunks of a run. A chunk that was filled once is never generated again:
    // when it unloads, its entities are put here, and when it loads again they come back as
    // they were left. Each entity is kept one of two ways:
    //  - whole (ecs::StoredEntity): its components are taken off it and the entity stays
    //    alive and bare, so every handle to it stays valid;
    //  - as a recipe (ChunkRecipes::describe), for common ones: the entity is destroyed
    //    and made again from the recipe (ChunkRecipes::make) when the chunk loads.
    // A chunk with nothing in it is kept too: that is what stops it being generated again.
    class ChunkStore {
        using Entry = std::variant<ecs::StoredEntity, EntityRecipe>;

        struct StoredChunk {
            std::string generator;
            std::vector<Entry> entries;
        };

        std::unordered_map<ChunkCoord, StoredChunk, ChunkCoordHash> stored;
        ChunkRecipes recipes;
        std::size_t wholeCount = 0;
        std::size_t recipesKept = 0;
        std::size_t bytes = 0;

        // adds the entry to the counts (sign +1) or takes it off them (-1)
        void count(const Entry& entry, int sign);
        // stores the chunk, in place of whatever it had here before
        void replace(ChunkCoord coord, StoredChunk chunk);

    public:
        // What comes back when a chunk loads: its generator and its entities, alive again
        struct Restored {
            std::string generator;
            std::vector<ecs::Entity> entities;
        };

        // which entities are kept as recipes (see ChunkRecipes); kept by clear()
        void setRecipes(ChunkRecipes chunkRecipes) { recipes = std::move(chunkRecipes); }

        // forgets every chunk (the bare entities are the world's to clear)
        void clear();

        // Puts the chunk's entities away (see the class comment), replacing whatever the
        // chunk had here before.
        void put(ecs::ECS& ecs, ChunkCoord coord, std::string generator, std::span<const ecs::Entity> entities);

        // Brings the chunk's entities back and forgets the chunk; nullopt when it isn't
        // here. Entities destroyed while put away, and recipes make() can't make any
        // more, are left out.
        [[nodiscard]] std::optional<Restored> take(ecs::ECS& ecs, ChunkCoord coord);

        [[nodiscard]] bool contains(const ChunkCoord coord) const { return stored.contains(coord); }
        [[nodiscard]] std::size_t chunkCount() const { return stored.size(); }
        // entities kept whole, kept as recipes, and what both take at least (the
        // components' sizeof, not what they point to)
        [[nodiscard]] std::size_t wholeEntityCount() const { return wholeCount; }
        [[nodiscard]] std::size_t recipeCount() const { return recipesKept; }
        [[nodiscard]] std::size_t byteCount() const { return bytes; }

        // Appends a record for every chunk here, its entities as recipes from `describe`
        // (an entity it gives nullopt for is left out and counted in `skipped`). The ones
        // kept whole are put back for a moment to be described, then put away again, so
        // nothing changes.
        void exportTo(ecs::ECS& ecs, const DescribeEntity& describe, std::vector<ChunkRecord>& records,
                      std::size_t& skipped);
        // Keeps every record as an unloaded chunk, to be filled from its recipes when it loads.
        void importFrom(std::vector<ChunkRecord> records);
    };
}

#endif //METEORSHIP_CHUNKSTORE_H
