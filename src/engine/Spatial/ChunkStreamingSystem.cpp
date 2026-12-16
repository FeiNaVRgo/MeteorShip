#include "engine/Spatial/ChunkStreamingSystem.h"

#include "engine/Core/Log.h"
#include "engine/Core/Math.h"
#include "engine/ECS/World.h"
#include "engine/Spatial/ChunkMap.h"
#include "engine/Spatial/SectorMap.h"

namespace ms::engine::spatial {
    void ChunkStreamingSystem::update(float) {
        auto& world = getWorld();
        auto& chunks = world.getChunks();
        auto& sectors = world.getSectors();
        const auto view = chunks.getGrid().rangeOf(core::visibleArea(world.getCamera()));

        // 1. sectors first, so a structure's group is there before its chunks are queued
        for (const auto coord : sectors.planAround(chunks.unloadRingFor(view), hooks.planSector)) {
            for (const auto& structure : sectors.find(coord)->structures) {
                if (structure.footprint.count() > 1 && !chunks.addGroup(structure.footprint)) {
                    log::writeOnce<log::Level::Warn>("structure group " + structure.id,
                                                     "Structure '{}' covers chunks another group has; it won't load as one",
                                                     structure.id);
                }
            }
        }
        // 2. the chunks
        chunks.update(world.getECS(), view, hooks);
    }
}
