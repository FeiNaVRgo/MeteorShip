#ifndef METEORSHIP_CHUNKMAP_H
#define METEORSHIP_CHUNKMAP_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include <boost/json/value.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ECS.h"
#include "engine/Spatial/ChunkGrid.h"

namespace ms::engine::spatial {
    // Where a chunk is in its life. A chunk that isn't in the map is unloaded: nothing of
    // it is in the world, apart from its save when it was generated before.
    enum class ChunkState : std::uint8_t {
        Queued, // should be loaded, waiting for its turn to be filled (generated or restored)
        Loaded, // filled, with its entities frozen (Dormant)
        Active, // filled, simulated and indexed
    };

    [[nodiscard]] std::string_view nameOf(ChunkState state);

    struct Chunk {
        ChunkState state = ChunkState::Queued;
        // the generator that filled it; empty while queued, or when no generator fits
        std::string generator;
        // what is in its keeping (ChunkMember): what its generator made and
        // what moved in since. Can hold entities that died or moved on; they are skipped.
        std::vector<ecs::Entity> members;
    };

    // A common entity kept as what it takes to make it again, instead of whole: a few
    // dozen bytes instead of every component (see ChunkRecipes). Also what a saved run
    // keeps of every entity (ChunkMap::exportChunks). The chunk map only keeps recipes and
    // hands them back: which kinds there are, and what each keeps in `data`, is the game's
    // (MeteorShip: world::RecipeKind, game/World/ChunkSystem.h).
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

    // A filled chunk as a saved run keeps it: the generator that filled it and everything
    // in it as recipes (ChunkMap::exportChunks / importChunks).
    struct ChunkRecord {
        ChunkCoord coord;
        std::string generator;
        std::vector<EntityRecipe> recipes;
    };

    // Which entities an unloading chunk keeps as recipes, and how to make them again.
    // describe() gives the recipe for an entity that can be made again from one (nullopt
    // keeps it whole); make() makes it, NullEntity when it can't any more (an enemy
    // definition that is gone). `index` counts the recipes in the chunk's save, for a
    // random stream per entity. Without them every entity is kept whole.
    struct ChunkRecipes {
        std::function<std::optional<EntityRecipe>(ecs::ECS&, ecs::Entity)> describe;
        std::function<ecs::Entity(const EntityRecipe&, ChunkCoord, std::size_t index)> make;
    };

    // What an unloaded chunk had in it, kept for the rest of the run: its entities put away
    // whole (ecs::StoredEntity), or as recipes for the common ones, so loading the chunk
    // again brings it back as it was left instead of generating it again.
    struct ChunkSave {
        using Entry = std::variant<ecs::StoredEntity, EntityRecipe>;
        std::string generator;
        std::vector<Entry> entities;
    };

    // How far each ring reaches past the chunks the view reaches into, in chunks.
    struct ChunkRings {
        int active = 1; // simulated and indexed
        int load = 2;   // generated ahead of the player and kept frozen
        int unload = 3; // a loaded chunk is unloaded only once it is further out than this
    };

    // How a chunk map streams: its rings, how many chunks it fills per step beyond the
    // active ring, and how many chunks across a group may be.
    struct ChunkMapConfig {
        ChunkRings rings;
        std::size_t generationsPerStep = 2;
        // a group is at most this many chunks across, so touching one can't wake half the map
        int maxGroupSide = 6;
    };

    // The chunks around the player and what lives in them. Every step update() moves
    // the rings with the view:
    //  - chunks entering the load ring are queued, then filled a few per step (nearest
    //    first, and every one in the active ring at once): generated the first time, and
    //    brought back from their save after that;
    //  - chunks in the active ring are Active, the rest of the load ring Loaded, and
    //    their entities are woken or frozen (Dormant) to match;
    //  - a group of chunks (addGroup: a structure or a big body that covers them all) is
    //    in a ring as soon as one of its chunks is, so it loads, wakes, freezes and
    //    unloads as one and nothing in it is ever half awake;
    //  - an entity in an active chunk that moves into another loaded chunk goes into that
    //    chunk's keeping, so whatever gives chase belongs to wherever it got to;
    //  - chunks further out than the unload ring are unloaded: their entities are put
    //    away in the chunk's save for when it loads again, whole (ecs::StoredEntity) or,
    //    for the common ones, as a recipe to make them again (ChunkRecipes).
    // So a chunk is generated once per run. Generation is seeded per chunk from the run
    // seed, so the same seed makes the same chunks. The ring between load and unload keeps
    // a chunk from being saved and brought back every time the player crosses its edge.
    class ChunkMap {
    public:
        // fills the chunk; whatever it makes goes through adopt()
        using Generate = std::function<void(ChunkCoord, Chunk&)>;

    private:
        struct Move {
            ecs::Entity entity;
            ChunkCoord to;
        };

        ChunkGrid grid;
        ChunkRings rings;
        std::size_t generationsPerStep;
        int maxGroupSide;
        std::unordered_map<ChunkCoord, Chunk, ChunkCoordHash> chunks;
        // every unloaded chunk that was generated, kept for the whole run
        std::unordered_map<ChunkCoord, ChunkSave, ChunkCoordHash> saves;
        ChunkRecipes recipes;
        std::size_t storedEntities = 0; // kept whole in all the saves
        std::size_t storedRecipes = 0;  // kept as recipes in all the saves
        std::size_t storedBytes = 0;
        std::uint64_t runSeed = 0;
        ChunkCoord origin;
        ChunkRange view, active, load, keep;
        // the active ring and the groups it touches, as one rectangle (for the spatial index)
        ChunkRange activeArea;
        std::vector<ChunkRange> groups;
        std::unordered_map<ChunkCoord, std::uint32_t, ChunkCoordHash> groupIndex; // into groups
        std::vector<std::uint32_t> touched; // scratch: the groups reaching into the load ring
        std::optional<ChunkCoord> generating;
        std::vector<ChunkCoord> queued; // scratch, kept between steps
        std::vector<Move> moves;        // scratch, kept between steps

        void setState(ecs::ECS& ecs, ChunkCoord coord, Chunk& chunk, ChunkState state) const;
        void save(ecs::ECS& ecs, ChunkCoord coord, const Chunk& chunk);
        void restore(ecs::ECS& ecs, ChunkCoord coord, Chunk& chunk, ChunkSave& save);
        void moveMembers(ecs::ECS& ecs);
        // the chunk is in `ring`, or in a group that reaches into it
        [[nodiscard]] bool inRing(ChunkCoord chunk, const ChunkRange& ring) const;

    public:
        explicit ChunkMap(const ChunkGrid grid, const ChunkMapConfig& config = {})
            : grid(grid), rings(config.rings), generationsPerStep(config.generationsPerStep),
              maxGroupSide(config.maxGroupSide) {}

        // A new run: forgets every chunk, save and group (the entities, stored ones
        // included, are the world's to clear). Chunks are seeded from `seed`; generators measure
        // distance from `origin`, the chunk the run starts in.
        void reset(std::uint64_t seed, ChunkCoord origin);
        // which entities unloading chunks keep as recipes (see ChunkRecipes); kept by reset()
        void setRecipes(ChunkRecipes chunkRecipes) { recipes = std::move(chunkRecipes); }

        // For writing a run to disk: every chunk that was filled, with everything in it as
        // a recipe from `describe` (nullopt leaves an entity out). That is the live entities
        // in the keeping of the filled chunks, and the saved chunks' entries; the ones kept
        // whole are put back for a moment to be described, then put away again. Changes
        // nothing else. `skipped` counts what describe left out.
        using Describe = std::function<std::optional<EntityRecipe>(ecs::ECS&, ecs::Entity)>;
        [[nodiscard]] std::vector<ChunkRecord> exportChunks(ecs::ECS& ecs, const Describe& describe,
                                                            std::size_t* skipped = nullptr);
        // A run read back from disk: reset(seed, origin), then every record becomes a saved
        // chunk, so it is filled from its recipes (ChunkRecipes::make) when it loads instead
        // of generated. Chunks with no record are generated as usual.
        void importChunks(std::uint64_t seed, ChunkCoord origin, std::vector<ChunkRecord> records);

        [[nodiscard]] const ChunkGrid& getGrid() const { return grid; }
        [[nodiscard]] const ChunkRings& getRings() const { return rings; }
        [[nodiscard]] int getMaxGroupSide() const { return maxGroupSide; }
        [[nodiscard]] ChunkCoord getOrigin() const { return origin; }

        // the active ring around a view that reaches into viewRange
        [[nodiscard]] ChunkRange activeRangeFor(const ChunkRange& viewRange) const {
            return viewRange.grown(rings.active);
        }
        // the rings as the last update() placed them
        [[nodiscard]] const ChunkRange& viewRange() const { return view; }
        [[nodiscard]] const ChunkRange& activeRange() const { return active; }
        [[nodiscard]] const ChunkRange& loadRange() const { return load; }
        [[nodiscard]] const ChunkRange& keepRange() const { return keep; }
        // The rectangle around the active ring and every group it touches: what the
        // spatial index must cover so everything awake can collide. Loaded chunks inside
        // it hold only dormant entities, which aren't indexed.
        [[nodiscard]] const ChunkRange& activeSpan() const { return activeArea; }

        // Makes the chunks a group (see the class comment), for the rest of the run. False,
        // changing nothing, when the range is empty, wider or taller than its maxGroupSide, or
        // overlaps another group. Chunks of it that are loaded already are fine: the next
        // update brings in the rest.
        bool addGroup(const ChunkRange& chunks);
        // the group the chunk is in, if any
        [[nodiscard]] std::optional<ChunkRange> groupOf(ChunkCoord chunk) const;
        [[nodiscard]] std::size_t groupCount() const { return groups.size(); }
        template<typename F>
        void forEachGroup(F&& f) const {
            for (const auto& group : groups) f(group);
        }

        // the seed a chunk is generated with: the same for the same run seed and chunk
        [[nodiscard]] std::uint64_t seedOf(ChunkCoord chunk) const;
        // chunks between it and the origin, a diagonal step counting as one
        [[nodiscard]] int distanceFromOrigin(ChunkCoord chunk) const;

        // One step: unloads (saving), queues, fills (every queued chunk in the active ring
        // and up to `budget` more, by default the config's generationsPerStep, nearest
        // first: generating new ones, restoring saved ones), wakes and freezes, and hands
        // what moved over to the chunk it is in now. See the class comment.
        void update(ecs::ECS& ecs, const ChunkRange& viewRange, const Generate& generate,
                    std::optional<std::size_t> budget = std::nullopt);

        // While a chunk is being generated: puts the entity in that chunk's keeping, frozen
        // when the chunk isn't active. Outside generation, or for an entity a chunk
        // already keeps, the entity is left as it is. Returns the entity.
        ecs::Entity adopt(ecs::ECS& ecs, ecs::Entity entity);
        // Puts the entity in the keeping of the chunk it is in, at any time (a rock's
        // pieces breaking off): frozen to match the chunk, and saved with it. False when
        // that chunk isn't filled yet, or a chunk keeps the entity already.
        bool takeIn(ecs::ECS& ecs, ecs::Entity entity);
        [[nodiscard]] std::optional<ChunkCoord> generatingChunk() const { return generating; }

        [[nodiscard]] const Chunk* find(ChunkCoord chunk) const;
        // the state of a chunk; nullopt when it is unloaded
        [[nodiscard]] std::optional<ChunkState> stateOf(ChunkCoord chunk) const;
        [[nodiscard]] std::size_t size() const { return chunks.size(); }
        [[nodiscard]] std::size_t count(ChunkState state) const;
        // the unloaded chunks kept as they were left
        [[nodiscard]] std::size_t savedCount() const { return saves.size(); }
        [[nodiscard]] bool isSaved(const ChunkCoord chunk) const { return saves.contains(chunk); }
        // the entities put away whole in all the saves, the ones kept as recipes, and
        // what both take at least (the components' sizeof, not what they point to)
        [[nodiscard]] std::size_t storedEntityCount() const { return storedEntities; }
        [[nodiscard]] std::size_t recipeCount() const { return storedRecipes; }
        [[nodiscard]] std::size_t storedByteCount() const { return storedBytes; }
        // the live entities in the chunk's keeping
        [[nodiscard]] std::size_t memberCount(ecs::ECS& ecs, ChunkCoord coord, const Chunk& chunk) const;

        // f(ChunkCoord, const Chunk&) for every chunk in the map, in no particular order
        template<typename F>
        void forEach(F&& f) const {
            for (const auto& [coord, chunk] : chunks) f(coord, chunk);
        }
    };
}

#endif //METEORSHIP_CHUNKMAP_H
