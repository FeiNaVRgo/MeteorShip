#ifndef METEORSHIP_CHUNKSTORE_H
#define METEORSHIP_CHUNKSTORE_H

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/Spatial/ChunkGrid.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Spatial/ChunkRecord.h"

namespace ms::engine::spatial {
    // Whether the entity is on its way out (dead, collected): stored whole until it is
    // removed, never made again
    using LeavingEntity = std::function<bool(ecs::ECS&, ecs::Entity)>;
    // Makes an entity again from what was saved of it (its recipe, then its saved
    // components: saves::loadComponents); NullEntity when it can't any more (an enemy
    // definition that is gone). `index` counts the saved entities in the chunk, for a
    // random stream per entity.
    using MakeEntity = std::function<ecs::Entity(const saves::SavedEntity&, ChunkCoord, std::size_t index)>;

    // The unloaded chunks of a run. A chunk that was filled once is never generated again:
    // when it unloads, its entities are put here, and when it loads again they come back as
    // they were left. Each entity is stored one of two ways:
    //  - saved (saves::SavedEntity), when it has a Recipe without keepWhole: the entity is
    //    destroyed, and made again from its recipe and saved components (`make`) when the
    //    chunk loads;
    //  - whole (ecs::StoredEntity), everything else: its components are taken off it and
    //    the entity stays alive and bare, so every handle to it stays valid.
    // A chunk with nothing in it is stored too: that is what stops it being generated again.
    class ChunkStore {
        using Entry = std::variant<ecs::StoredEntity, saves::SavedEntity>;

        struct StoredChunk {
            std::string generator;
            std::vector<Entry> entries;
        };

        std::unordered_map<ChunkCoord, StoredChunk, ChunkCoordHash> stored;
        std::size_t wholeCount = 0;
        std::size_t savedCount = 0;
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

        // forgets every chunk (the bare entities are the world's to clear)
        void clear();

        // Stores the chunk's entities (see the class comment), replacing whatever the
        // chunk had here before. One `leaving` says is on its way out is stored whole.
        void put(ecs::ECS& ecs, ChunkCoord coord, std::string generator, std::span<const ecs::Entity> entities,
                 const LeavingEntity& leaving);

        // Brings the chunk's entities back and forgets the chunk; nullopt when it isn't
        // here. Entities destroyed while stored, and saved ones `make` can't make (or any
        // saved one, without it), are left out.
        [[nodiscard]] std::optional<Restored> take(ecs::ECS& ecs, ChunkCoord coord, const MakeEntity& make);

        [[nodiscard]] bool contains(const ChunkCoord coord) const { return stored.contains(coord); }
        [[nodiscard]] std::size_t chunkCount() const { return stored.size(); }
        // entities stored whole, stored saved, and what both take at least (the components'
        // sizeof, not what they point to; a saved one's JSON as text)
        [[nodiscard]] std::size_t wholeEntityCount() const { return wholeCount; }
        [[nodiscard]] std::size_t recipeCount() const { return savedCount; }
        [[nodiscard]] std::size_t byteCount() const { return bytes; }

        // Appends a record for every chunk here, with every entity that can be made again
        // (one without a Recipe, or `leaving`, is left out and counted in `skipped`). The
        // ones stored whole are restored for a moment to be saved, then stored again, so
        // nothing changes.
        void exportTo(ecs::ECS& ecs, const LeavingEntity& leaving, std::vector<ChunkRecord>& records, std::size_t& skipped);
        // Stores every record as an unloaded chunk, to be filled from its saved entities when it loads.
        void importFrom(std::vector<ChunkRecord> records);
    };
}

#endif //METEORSHIP_CHUNKSTORE_H
