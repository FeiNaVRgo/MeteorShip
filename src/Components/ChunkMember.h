#ifndef METEORSHIP_CHUNKMEMBER_H
#define METEORSHIP_CHUNKMEMBER_H

#include <cstdint>

#include "Systems/Spatial/ChunkGrid.h"

namespace ms::components {
    // Made by a chunk's generator, which owns it (see Systems/Spatial/ChunkMap.h). The
    // entity is frozen while its chunk is loaded but not active, and leaves the world
    // when the chunk is unloaded, to be made again when the chunk is generated again.
    // Once it leaves its chunk (an enemy giving chase) it is released: the chunk counts
    // it as gone and it lives on like anything else. Chunk enemies never count towards
    // clearing a wave, released or not.
    struct ChunkMember {
        systems::ChunkCoord home;
        std::uint32_t index = 0; // the order its generator made it in
        bool released = false;
    };

    // In a loaded chunk that isn't active: nothing moves, thinks, shoots, animates or
    // draws it until the chunk is active again.
    struct Dormant {};
}

#endif //METEORSHIP_CHUNKMEMBER_H
