#ifndef METEORSHIP_CHUNKMEMBER_H
#define METEORSHIP_CHUNKMEMBER_H

#include "engine/Systems/Spatial/ChunkGrid.h"

namespace ms::engine::components {
    // In a chunk's keeping (see Systems/Spatial/ChunkMap.h): made by the chunk's generator,
    // or moved in from another chunk since. It is frozen while its chunk is loaded but not
    // active, and put away whole with the chunk when the chunk unloads, to come back as it
    // was left. When it moves into another loaded chunk that chunk takes it over, so an
    // enemy giving chase belongs to wherever it got to. Chunk enemies never count towards
    // clearing a wave.
    struct ChunkMember {
        systems::ChunkCoord home; // the chunk whose keeping it is in
    };

    // In a loaded chunk that isn't active: nothing moves, thinks, shoots, animates or
    // draws it until the chunk is active again.
    struct Dormant {};
}

#endif //METEORSHIP_CHUNKMEMBER_H
