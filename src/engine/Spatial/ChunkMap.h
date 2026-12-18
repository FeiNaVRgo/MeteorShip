#ifndef METEORSHIP_CHUNKMAP_H
#define METEORSHIP_CHUNKMAP_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/Spatial/ChunkGrid.h"
#include "engine/Spatial/ChunkHooks.h"
#include "engine/Spatial/ChunkStore.h"

namespace ms::engine::spatial {
    // Where a chunk is in its life. A chunk that isn't in the map is unloaded: nothing of
    // it is in the world, apart from what is stored of it (ChunkStore).
    enum class ChunkState : std::uint8_t {
        Queued, // should be loaded, waiting for its turn to be filled (generated or restored)
        Loaded, // filled, with its members frozen (Dormant)
        Active, // filled, simulated and indexed
    };

    [[nodiscard]] std::string_view nameOf(ChunkState state);

    struct Chunk {
        ChunkState state = ChunkState::Queued;
        // the generator that filled it; empty while queued, or when no generator fits
        std::string generator;
    };

    // How far each ring reaches past the chunks the view reaches into, in chunks.
    // Each ring reaches at least as far as the one before it; a ChunkMap puts the rings it
    // is given in order (ordered()).
    struct ChunkRings {
        int active = 1; // simulated and indexed
        int load = 2;   // generated ahead of the player and kept frozen
        int unload = 3; // a loaded chunk is unloaded only once it is further out than this

        bool operator==(const ChunkRings&) const = default;

        // none below 0, and none reaching less far than the one before it
        [[nodiscard]] ChunkRings ordered() const {
            const int a = std::max(active, 0);
            const int l = std::max(load, a);
            return {.active = a, .load = l, .unload = std::max(unload, l)};
        }
    };

    // How a chunk map streams: its rings, how many chunks it fills per step beyond the
    // active ring, and how many chunks across a group may be.
    struct ChunkMapConfig {
        ChunkRings rings;
        std::size_t generationsPerStep = 2;
        // a group is at most this many chunks across, so touching one can't wake half the map
        int maxGroupSide = 6;
    };

    // The chunks around the view and what lives in them.
    //
    // Words used here (and in ChunkStore, ChunkMember and ChunkStreamingSystem):
    //  - a *ring* is one of the rectangles of chunks around the view (ChunkRings): the
    //    active ring, the load ring and the unload ring. Any other rectangle of chunks
    //    is a *range*.
    //  - a chunk is *filled* once it has its entities: generated the first time, and
    //    restored from the store after that.
    //  - a *member* of a chunk is an entity whose ChunkMember component names that chunk
    //    as its home. The component is the only record of it: the chunk keeps no list.
    //  - a *unit* is what loads, wakes, freezes and unloads as one: a single chunk, or a
    //    group of chunks (addGroup: a structure or a body too big for one chunk). A unit
    //    is in a ring as soon as one of its chunks is, so nothing in it is ever half awake.
    //  - an unloaded chunk's members are *stored* (ChunkStore), each one *whole* or as its
    //    *recipe* (ecs::Recipe) with its saved components (saves::SavedEntity), which is
    //    also how a saved run on disk keeps them (exportChunks).
    //
    // ChunkStreamingSystem drives it: every step, update() places the rings around the
    // view, then, with the game's hooks (ChunkHooks):
    //  1. stores the filled units past the unload ring, with their members (ChunkStore),
    //     and drops the queued ones that left the load ring;
    //  2. queues the units in the load ring and fills them, nearest first: all of every
    //     unit that reaches the active ring, and up to `budget` chunks more. A chunk is
    //     filled from the store when it was filled before, and generated otherwise
    //     (ChunkHooks::generate);
    //  3. makes the units in the active ring Active and the rest Loaded, and wakes or
    //     freezes (Dormant) their members to match;
    //  4. hands each awake member that moved into another filled chunk over to it, so
    //     whatever gives chase belongs to wherever it got to.
    // So a chunk is generated once per run, seeded from the run seed and its place, and
    // the same seed makes the same chunks. The gap between the load and unload rings keeps
    // a chunk from being stored and filled again each time the player crosses its edge.
    class ChunkMap {
        ChunkGrid grid;
        ChunkRings rings;
        std::size_t generationsPerStep;
        int maxGroupSide;
        std::unordered_map<ChunkCoord, Chunk, ChunkCoordHash> chunks;
        ChunkStore stored;
        std::uint64_t runSeed = 0;
        ChunkCoord origin;
        ChunkRange view, active, load, unload; // the view's range and the three rings
        // the active ring and the groups it touches, as one range (see activeSpan)
        ChunkRange span;
        std::vector<ChunkRange> groups;
        std::unordered_map<ChunkCoord, std::uint32_t, ChunkCoordHash> groupIndex; // into groups
        std::vector<ChunkRange> units; // scratch: the units in the load ring, kept between steps

        // the chunk's group, or the chunk on its own
        [[nodiscard]] ChunkRange unitOf(ChunkCoord chunk) const;
        // the steps of update(), in order
        void unloadFarUnits(ecs::ECS& ecs, const ChunkHooks& hooks);
        void queueUnits();
        void fillUnits(ecs::ECS& ecs, const ChunkHooks& hooks, std::size_t budget);
        void applyStates(ecs::ECS& ecs);
        void rehomeMovers(ecs::ECS& ecs);
        void fill(ecs::ECS& ecs, ChunkCoord coord, Chunk& chunk, ChunkState state, const ChunkHooks& hooks);

    public:
        explicit ChunkMap(const ChunkGrid grid, const ChunkMapConfig& config = {})
            : grid(grid), rings(config.rings.ordered()), generationsPerStep(config.generationsPerStep),
              maxGroupSide(config.maxGroupSide) {}

        // A new run: forgets every chunk, stored chunk and group (the entities, the bare
        // ones stored whole included, are the world's to clear). Chunks are seeded from `seed`;
        // generators measure distance from `origin`, the chunk the run starts in.
        void reset(std::uint64_t seed, ChunkCoord origin);
        // the unloaded chunks and what they hold
        [[nodiscard]] const ChunkStore& store() const { return stored; }

        // For writing a run to disk: every chunk that was filled, loaded or stored, with
        // everything in it that can be made again (saves::saveEntity: it has a Recipe).
        // That is its members, and also what has a Recipe without being anyone's member
        // (an enemy a script made), in the filled chunk it lies in; it is a member of that
        // chunk once the run is carried on. A member without a Recipe, one `leaving` says is
        // on its way out, and a loose one outside every filled chunk are left out and
        // counted in `skipped`. Changes nothing.
        [[nodiscard]] std::vector<ChunkRecord> exportChunks(ecs::ECS& ecs, const LeavingEntity& leaving,
                                                            std::size_t* skipped = nullptr);
        // A run read back from disk: reset(seed, origin), then every record becomes a stored
        // chunk, filled from its saved entities (ChunkHooks::make) when it loads instead of
        // generated. Chunks with no record are generated as usual.
        void importChunks(std::uint64_t seed, ChunkCoord origin, std::vector<ChunkRecord> records);

        [[nodiscard]] const ChunkGrid& getGrid() const { return grid; }
        // the rings as given, put in order (ChunkRings::ordered)
        [[nodiscard]] const ChunkRings& getRings() const { return rings; }
        [[nodiscard]] int getMaxGroupSide() const { return maxGroupSide; }
        [[nodiscard]] ChunkCoord getOrigin() const { return origin; }

        // the unload ring around a view that reaches into viewRange: the chunks that may be
        // loaded, and so the sectors that must be planned first
        [[nodiscard]] ChunkRange unloadRingFor(const ChunkRange& viewRange) const {
            return viewRange.grown(rings.unload);
        }
        // the range the view reaches into, and the rings around it, as the last update()
        // placed them
        [[nodiscard]] const ChunkRange& viewRange() const { return view; }
        [[nodiscard]] const ChunkRange& activeRing() const { return active; }
        [[nodiscard]] const ChunkRange& loadRing() const { return load; }
        [[nodiscard]] const ChunkRange& unloadRing() const { return unload; }
        // The range around the active ring and every group it touches, so every Active
        // chunk: what the spatial index must cover so everything awake can collide. Loaded
        // chunks inside it hold only dormant entities, which aren't indexed.
        [[nodiscard]] const ChunkRange& activeSpan() const { return span; }

        // Makes the chunks a group, a unit (see the class comment), for the rest of the
        // run. False, changing nothing, when the range is empty, wider or taller than
        // maxGroupSide, or overlaps another group. Chunks of it that are loaded already are
        // fine: the next update brings in the rest.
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

        // One step: the four of the class comment (planSector isn't used here; see
        // ChunkStreamingSystem). `budget` is how many chunks beyond the active ring it may
        // fill, by default the config's generationsPerStep.
        void update(ecs::ECS& ecs, const ChunkRange& viewRange, const ChunkHooks& hooks,
                    std::optional<std::size_t> budget = std::nullopt);

        // Makes the entity a member of the chunk: frozen unless the chunk is active, and
        // stored with it when it unloads. False, changing nothing, when the entity is dead
        // or a member already, or the chunk isn't filled (unloaded, or still queued; a
        // chunk counts as filled while its generator runs).
        bool addMember(ecs::ECS& ecs, ecs::Entity entity, ChunkCoord coord);
        // the same, for the chunk the entity is in (by its Transform; false without one)
        bool addMember(ecs::ECS& ecs, ecs::Entity entity);
        // the chunk's members (allocates; for debugging and tests), and how many there are
        [[nodiscard]] static std::vector<ecs::Entity> membersOf(ecs::ECS& ecs, ChunkCoord coord);
        [[nodiscard]] static std::size_t memberCount(ecs::ECS& ecs, ChunkCoord coord);

        [[nodiscard]] const Chunk* find(ChunkCoord chunk) const;
        // the state of a chunk; nullopt when it is unloaded
        [[nodiscard]] std::optional<ChunkState> stateOf(ChunkCoord chunk) const;
        [[nodiscard]] std::size_t size() const { return chunks.size(); }
        [[nodiscard]] std::size_t count(ChunkState state) const;

        // f(ChunkCoord, const Chunk&) for every chunk in the map, in no particular order
        template<typename F>
        void forEach(F&& f) const {
            for (const auto& [coord, chunk] : chunks) f(coord, chunk);
        }
    };
}

#endif //METEORSHIP_CHUNKMAP_H
