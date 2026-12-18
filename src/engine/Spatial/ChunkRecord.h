#ifndef METEORSHIP_CHUNKRECORD_H
#define METEORSHIP_CHUNKRECORD_H

#include <string>
#include <vector>

#include "engine/Saves/SavedEntity.h"
#include "engine/Spatial/ChunkGrid.h"

namespace ms::engine::spatial {
    // A filled chunk as a saved run keeps it on disk: the generator that filled it and
    // everything in it that can be made again (engine/Saves/SavedEntity.h).
    struct ChunkRecord {
        ChunkCoord coord;
        std::string generator;
        std::vector<saves::SavedEntity> entities;
    };
}

#endif //METEORSHIP_CHUNKRECORD_H
