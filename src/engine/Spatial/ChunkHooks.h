#ifndef METEORSHIP_CHUNKHOOKS_H
#define METEORSHIP_CHUNKHOOKS_H

#include <functional>

#include "engine/Spatial/ChunkGrid.h"
#include "engine/Spatial/ChunkStore.h"
#include "engine/Spatial/SectorMap.h"

namespace ms::engine::spatial {
    struct Chunk; // Spatial/ChunkMap.h

    // How a game fills its world and stores what is in it: everything the engine's chunk
    // streaming asks of the game (ChunkStreamingSystem). Any hook may be left empty; with
    // none, the chunks stream but stay empty, and everything in them is stored whole.
    struct ChunkHooks {
        // Lays out a sector's structures (SectorMap), before any of its chunks loads.
        SectorMap::Plan planSector;
        // Fills a chunk the first time it loads, and sets chunk.generator. Whatever it
        // makes joins the chunk through ChunkMap::addMember(ecs, entity, coord).
        std::function<void(ChunkCoord, Chunk&)> generate;
        // Whether an entity is on its way out (dead, collected), so a chunk doesn't save it to
        // be made again; empty: none is. (What is saved is up to the entity: its Recipe.)
        LeavingEntity leaving;
        // Makes an entity again from what was saved of it when its chunk loads.
        MakeEntity make;
    };
}

#endif //METEORSHIP_CHUNKHOOKS_H
