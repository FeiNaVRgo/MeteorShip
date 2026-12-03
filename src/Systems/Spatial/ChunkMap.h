#ifndef METEORSHIP_CHUNKMAP_H
#define METEORSHIP_CHUNKMAP_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ECS/ECS.h"
#include "Systems/Spatial/ChunkGrid.h"

namespace ms::systems {
    // Where a chunk is in its life. A chunk that isn't in the map is unloaded: nothing of
    // it exists, apart from its record of what the player already took there.
    enum class ChunkState : std::uint8_t {
        Queued, // should be loaded, waiting for its turn to be generated
        Loaded, // generated, with its entities frozen (Dormant)
        Active, // generated, simulated and indexed
    };

    [[nodiscard]] std::string_view nameOf(ChunkState state);

    struct ChunkCoordHash {
        std::size_t operator()(const ChunkCoord chunk) const noexcept {
            const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.x));
            const auto y = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.y));
            return std::hash<std::uint64_t>{}(x << 32 | y);
        }
    };

    struct Chunk {
        ChunkState state = ChunkState::Queued;
        // the generator that filled it; empty while queued, or when no generator fits
        std::string generator;
        // what its generator made, in order; NullEntity where the player already took
        // that one on an earlier visit
        std::vector<ecs::Entity> made;
    };

    // How far each ring reaches past the chunks the view reaches into, in chunks.
    struct ChunkRings {
        int active = 1; // simulated and indexed
        int load = 2;   // generated ahead of the player and kept frozen
        int unload = 3; // a loaded chunk is unloaded only once it is further out than this
    };

    // The chunks around the player and what lives in them. Every step update() moves
    // the rings with the view:
    //  - chunks entering the load ring are queued, then generated a few per step
    //    (nearest first, and every one in the active ring at once);
    //  - chunks in the active ring are Active, the rest of the load ring Loaded, and
    //    their entities are woken or frozen (components::Dormant) to match;
    //  - chunks further out than the unload ring are unloaded: their entities leave the
    //    world, and the chunk notes which of them were taken (killed, collected or
    //    wandered off) so generating it again doesn't bring those back.
    // Generation is seeded per chunk from the run seed, so a chunk is the same every time
    // it is generated in a run. The ring between load and unload keeps a chunk from being
    // unloaded and generated again every time the player crosses its edge.
    class ChunkMap {
    public:
        // fills the chunk; whatever it makes goes through adopt()
        using Generate = std::function<void(ChunkCoord, Chunk&)>;
        // takes an unloaded chunk's entity out of the world (World::queueRemoval in the game)
        using Remove = std::function<void(ecs::Entity)>;

        static constexpr std::size_t DefaultGenerationsPerStep = 2;

    private:
        ChunkGrid grid;
        ChunkRings rings;
        std::unordered_map<ChunkCoord, Chunk, ChunkCoordHash> chunks;
        // by chunk, the sorted indices of what is gone for good; kept for the whole run
        std::unordered_map<ChunkCoord, std::vector<std::uint32_t>, ChunkCoordHash> taken;
        std::uint64_t runSeed = 0;
        ChunkCoord origin;
        ChunkRange view, active, load, keep;
        std::optional<ChunkCoord> generating;
        Remove remover;
        std::vector<ChunkCoord> queued; // scratch, kept between steps

        [[nodiscard]] bool isTaken(ChunkCoord chunk, std::uint32_t index) const;
        void removeEntity(ecs::ECS& ecs, ecs::Entity entity) const;
        void setState(ecs::ECS& ecs, Chunk& chunk, ChunkState state) const;
        void unload(ecs::ECS& ecs, ChunkCoord coord, const Chunk& chunk);
        void releaseWanderers(ecs::ECS& ecs, ChunkCoord coord, const Chunk& chunk) const;

    public:
        explicit ChunkMap(const ChunkGrid grid, const ChunkRings rings = {}) : grid(grid), rings(rings) {}

        // A new run: forgets every chunk and record (the entities are the world's to
        // clear). Chunks are seeded from `seed`; generators measure distance from
        // `origin`, the chunk the run starts in.
        void reset(std::uint64_t seed, ChunkCoord origin);
        // how unloaded entities leave the world; without one they are destroyed at once
        void setRemover(Remove remove) { remover = std::move(remove); }

        [[nodiscard]] const ChunkGrid& getGrid() const { return grid; }
        [[nodiscard]] const ChunkRings& getRings() const { return rings; }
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

        // the seed a chunk is generated with: the same for the same run seed and chunk
        [[nodiscard]] std::uint64_t seedOf(ChunkCoord chunk) const;
        // chunks between it and the origin, a diagonal step counting as one
        [[nodiscard]] int distanceFromOrigin(ChunkCoord chunk) const;

        // One step: unloads, queues, generates (every queued chunk in the active ring and
        // up to `budget` more, nearest first), wakes and freezes, and releases what left
        // its chunk. See the class comment.
        void update(ecs::ECS& ecs, const ChunkRange& viewRange, const Generate& generate,
                    std::size_t budget = DefaultGenerationsPerStep);

        // While a chunk is being generated: makes the entity that chunk's next one. It is
        // frozen when the chunk isn't active, and removed at once (NullEntity returned)
        // when the player already took that one on an earlier visit. Outside generation,
        // or for an entity a chunk already owns, the entity is returned unchanged.
        ecs::Entity adopt(ecs::ECS& ecs, ecs::Entity entity);
        [[nodiscard]] std::optional<ChunkCoord> generatingChunk() const { return generating; }

        [[nodiscard]] const Chunk* find(ChunkCoord chunk) const;
        // the state of a chunk; nullopt when it is unloaded
        [[nodiscard]] std::optional<ChunkState> stateOf(ChunkCoord chunk) const;
        [[nodiscard]] std::size_t size() const { return chunks.size(); }
        [[nodiscard]] std::size_t count(ChunkState state) const;
        // chunks (loaded or not) where something is gone for good
        [[nodiscard]] std::size_t recordCount() const { return taken.size(); }
        // how many of the chunk's entities are gone for good, as of its last unload
        [[nodiscard]] std::size_t takenCount(ChunkCoord chunk) const;
        // what the chunk made that is still there and still its own
        [[nodiscard]] std::size_t ownedCount(ecs::ECS& ecs, const Chunk& chunk) const;

        // f(ChunkCoord, const Chunk&) for every chunk in the map, in no particular order
        template<typename F>
        void forEach(F&& f) const {
            for (const auto& [coord, chunk] : chunks) f(coord, chunk);
        }
    };
}

#endif //METEORSHIP_CHUNKMAP_H
