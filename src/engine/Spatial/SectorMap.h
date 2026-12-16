#ifndef METEORSHIP_SECTORMAP_H
#define METEORSHIP_SECTORMAP_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include <boost/json/value.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Spatial/ChunkGrid.h"

namespace ms::engine::spatial {
    // One thing a structure is made of, where its plan put it (Lua: plan:body...). Like an
    // EntityRecipe, its kind and data are the game's: the sector map only places it.
    struct StructurePiece {
        std::string kind;       // which of the game's ways to make it ("body", "enemy"...)
        std::string id;         // which one of its kind: a body kind, a definition...
        sf::Vector2f position;
        float rotation = 0.f;   // degrees
        sf::Vector2f velocity;  // px/s
        float spin = 0.f;       // degrees per second
        float scale = 1.f;
        std::uint64_t seed = 0; // what its kind makes it from
        float radius = 0.f;     // how far it reaches from its position, for the footprint
        boost::json::value data; // anything else its kind needs (what scrap is worth...)
    };

    // Something a sector holds: the pieces its plan laid out around a centre.
    struct Structure {
        std::string id; // its definition
        sf::Vector2f center;
        int distance = 0; // chunks from where the run started to the centre's chunk
        // the chunks its pieces reach; empty when it has none
        ChunkRange footprint;
        std::vector<StructurePiece> pieces;
    };

    // a sector's place in the sector grid, like a chunk's in the chunk grid
    using SectorCoord = ChunkCoord;

    struct Sector {
        std::vector<Structure> structures;
    };

    // The layer above the chunks. The world is split into square sectors of sectorSide
    // chunks, and each is planned once per run, before any of its chunks loads: its plan
    // places structures, things too big for one chunk (an asteroid field, a station). A
    // structure reaches at most structureReach chunks around its centre's chunk, and
    // never out of its sector, so its footprint is a small rectangle of chunks that the
    // chunk map can load as one group, and the chunks it covers fill themselves with its
    // pieces instead of running a generator (ChunkStreamingSystem, ChunkHooks).
    class SectorMap {
    public:
        static constexpr int DefaultSectorSide = 8;
        static constexpr int DefaultStructureReach = 2;
        // fills a sector that has just been planned
        using Plan = std::function<void(SectorCoord, Sector&)>;

    private:
        ChunkGrid grid;
        int sectorSide;
        int structureReach;
        std::unordered_map<SectorCoord, Sector, ChunkCoordHash> sectors;
        std::size_t structures = 0;
        std::vector<SectorCoord> planned; // scratch: what the last planAround planned

    public:
        // sectorSide chunks across each sector; a structure reaches structureReach chunks
        // around its centre's chunk (kept inside its sector, so at most half a sector)
        explicit SectorMap(const ChunkGrid grid, const int sectorSide = DefaultSectorSide,
                           const int structureReach = DefaultStructureReach)
            : grid(grid), sectorSide(std::max(sectorSide, 1)),
              structureReach(std::clamp(structureReach, 0, (std::max(sectorSide, 1) - 1) / 2)) {}

        // a new run: forgets every sector
        void clear() {
            sectors.clear();
            structures = 0;
        }

        [[nodiscard]] const ChunkGrid& getGrid() const { return grid; }
        [[nodiscard]] int getSectorSide() const { return sectorSide; }
        [[nodiscard]] int getStructureReach() const { return structureReach; }
        [[nodiscard]] SectorCoord sectorOf(ChunkCoord chunk) const;
        [[nodiscard]] ChunkRange chunksOf(SectorCoord sector) const;
        // the chunks a structure centred here may reach, inside its sector
        [[nodiscard]] ChunkRange reachOf(sf::Vector2f center) const;
        // where in a sector a structure's centre may go so that all of its reach is in it
        [[nodiscard]] sf::FloatRect centerAreaOf(SectorCoord sector) const;

        // Plans every sector the chunks reach into that isn't planned yet with plan(),
        // then drops the pieces of each new structure that don't fit in its reach and
        // works out its footprint. Returns the sectors it planned (until the next call).
        const std::vector<SectorCoord>& planAround(const ChunkRange& chunks, const Plan& plan);

        [[nodiscard]] const Sector* find(SectorCoord sector) const;
        // the structure whose footprint holds the chunk; nullptr when none, or when its
        // sector isn't planned yet
        [[nodiscard]] const Structure* structureAt(ChunkCoord chunk) const;
        [[nodiscard]] std::size_t sectorCount() const { return sectors.size(); }
        [[nodiscard]] std::size_t structureCount() const { return structures; }

        // f(SectorCoord, const Structure&) for every structure planned, in no particular order
        template<typename F>
        void forEachStructure(F&& f) const {
            for (const auto& [coord, sector] : sectors) {
                for (const auto& structure : sector.structures) f(coord, structure);
            }
        }

        // Drops the pieces that reach out of `reach` and sets the footprint to the chunks
        // the rest reach.
        static void settle(Structure& structure, const ChunkGrid& grid, const ChunkRange& reach);
    };
}

#endif //METEORSHIP_SECTORMAP_H
