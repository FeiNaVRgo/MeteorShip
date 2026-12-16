#ifndef METEORSHIP_CHUNKMEMBER_H
#define METEORSHIP_CHUNKMEMBER_H

#include "engine/Spatial/ChunkGrid.h"

namespace ms::engine::spatial {
    // A member of a chunk (see Spatial/ChunkMap.h): made by the chunk's generator, added
    // with ChunkMap::addMember, or moved in from another chunk since. This component is the
    // only record of it. A member is frozen while its chunk is loaded but not active, and
    // stored with the chunk when the chunk unloads (Spatial/ChunkStore.h), to come back as
    // it was left. When it moves into another filled chunk it becomes that chunk's member,
    // so an enemy giving chase belongs to wherever it got to. Chunk enemies never count
    // towards clearing a wave.
    struct ChunkMember {
        ChunkCoord home; // the chunk it is a member of
    };

    // In a loaded chunk that isn't active: nothing moves, thinks, shoots, animates or
    // draws it until the chunk is active again.
    struct Dormant {};
}

#endif //METEORSHIP_CHUNKMEMBER_H
