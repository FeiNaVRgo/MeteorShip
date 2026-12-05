#include "engine/Systems/Spatial/SectorMap.h"

#include <algorithm>

namespace ms::engine::systems {
    namespace {
        // rounds towards minus infinity, so chunk -1 is in sector -1
        int floorDiv(const int value, const int divisor) {
            const int quotient = value / divisor;
            return quotient * divisor > value ? quotient - 1 : quotient;
        }
    }

    SectorCoord SectorMap::sectorOf(const ChunkCoord chunk) const {
        return {floorDiv(chunk.x, SectorSide), floorDiv(chunk.y, SectorSide)};
    }

    ChunkRange SectorMap::chunksOf(const SectorCoord sector) const {
        const ChunkCoord min{sector.x * SectorSide, sector.y * SectorSide};
        return {min, {min.x + SectorSide - 1, min.y + SectorSide - 1}};
    }

    ChunkRange SectorMap::reachOf(const sf::Vector2f center) const {
        const auto chunk = grid.coordOf(center);
        const ChunkRange around{{chunk.x - StructureReach, chunk.y - StructureReach},
                                {chunk.x + StructureReach, chunk.y + StructureReach}};
        return around.overlap(chunksOf(sectorOf(chunk)));
    }

    sf::FloatRect SectorMap::centerAreaOf(const SectorCoord sector) const {
        return grid.boundsOf(chunksOf(sector).grown(-StructureReach));
    }

    void SectorMap::settle(Structure& structure, const ChunkGrid& grid, const ChunkRange& reach) {
        const auto area = grid.boundsOf(reach);
        const auto boundsOf = [](const StructurePiece& piece) {
            const sf::Vector2f half{piece.radius, piece.radius};
            return sf::FloatRect(piece.position - half, half * 2.f);
        };
        // strictly inside, so a piece touching the far edge doesn't reach one chunk more
        std::erase_if(structure.pieces, [&](const StructurePiece& piece) {
            const auto bounds = boundsOf(piece);
            return reach.empty() || bounds.position.x < area.position.x || bounds.position.y < area.position.y ||
                   bounds.position.x + bounds.size.x >= area.position.x + area.size.x ||
                   bounds.position.y + bounds.size.y >= area.position.y + area.size.y;
        });
        structure.footprint = {};
        for (const auto& piece : structure.pieces) {
            structure.footprint = structure.footprint.merged(grid.rangeOf(boundsOf(piece)));
        }
    }

    const std::vector<SectorCoord>& SectorMap::planAround(const ChunkRange& chunks, const Plan& plan) {
        planned.clear();
        if (chunks.empty()) return planned;
        const ChunkRange around{sectorOf(chunks.min), sectorOf(chunks.max)};
        around.forEach([&](const SectorCoord coord) {
            auto [found, fresh] = sectors.try_emplace(coord);
            if (!fresh) return;
            auto& sector = found->second;
            if (plan) plan(coord, sector);
            for (auto& structure : sector.structures) {
                // never out of its sector, wherever the plan put its centre
                settle(structure, grid, reachOf(structure.center).overlap(chunksOf(coord)));
            }
            structures += sector.structures.size();
            planned.push_back(coord);
        });
        return planned;
    }

    const Sector* SectorMap::find(const SectorCoord sector) const {
        const auto found = sectors.find(sector);
        return found == sectors.end() ? nullptr : &found->second;
    }

    const Structure* SectorMap::structureAt(const ChunkCoord chunk) const {
        const auto* sector = find(sectorOf(chunk));
        if (!sector) return nullptr;
        for (const auto& structure : sector->structures) {
            if (structure.footprint.contains(chunk)) return &structure;
        }
        return nullptr;
    }
}
