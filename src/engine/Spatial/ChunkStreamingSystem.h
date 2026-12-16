#ifndef METEORSHIP_CHUNKSTREAMINGSYSTEM_H
#define METEORSHIP_CHUNKSTREAMINGSYSTEM_H

#include <utility>

#include "engine/ECS/System.h"
#include "engine/Spatial/ChunkHooks.h"

namespace ms::engine::spatial {
    // Streams the world around the camera every step, with the game's hooks:
    //  1. plans every sector the unload ring reaches that isn't planned yet
    //     (SectorMap::planAround, ChunkHooks::planSector), and makes the footprint of each
    //     new structure that covers more than one chunk a chunk group, so it loads and
    //     wakes as one. A sector is planned before any of its chunks can load;
    //  2. moves the chunks' rings with the view (ChunkMap::update): loads, fills, wakes,
    //     freezes and unloads.
    // Register it before anything that moves, and before SpatialIndexSystem, which indexes
    // the chunks this wakes.
    class ChunkStreamingSystem : public ecs::System {
        ChunkHooks hooks;

    public:
        explicit ChunkStreamingSystem(ChunkHooks hooks = {}) : hooks(std::move(hooks)) {}

        void update(float) override;
    };
}

#endif //METEORSHIP_CHUNKSTREAMINGSYSTEM_H
