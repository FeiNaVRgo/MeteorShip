#ifndef METEORSHIP_DEFINITION_LOADER_H
#define METEORSHIP_DEFINITION_LOADER_H

// Reads the spell, turret, enemy and obstacle definitions from
// assets/entities/<kind>/*.json, the chunk generators from assets/chunks/*.json, the
// structures from assets/structures/*.json and the player ship file. A broken
// definition is logged and skipped; the rest load.

#include <filesystem>
#include <vector>

#include "game/Content/Definitions.h"

namespace ms::engine::scripting {
    class ScriptManager;
}
namespace ms::engine::utility {
    class AssetManager;
}
namespace ms::content {
    class DefinitionLoader {
        engine::scripting::ScriptManager& scripts;
        const engine::utility::AssetManager& assets;

    public:
        DefinitionLoader(engine::scripting::ScriptManager& scripts, const engine::utility::AssetManager& assets)
            : scripts(scripts), assets(assets) {}

        [[nodiscard]] std::vector<SpellDefinition> loadSpells() const;
        [[nodiscard]] std::vector<TurretDefinition> loadTurrets() const;
        [[nodiscard]] std::vector<EnemyDefinition> loadEnemies() const;
        [[nodiscard]] std::vector<ChunkGeneratorDefinition> loadChunkGenerators() const;
        [[nodiscard]] std::vector<ObstacleDefinition> loadObstacles() const;
        [[nodiscard]] std::vector<StructureDefinition> loadStructures() const;

        // Throws std::runtime_error naming the file and field when it is missing or wrong.
        [[nodiscard]] ShipDefinition loadShip(const std::filesystem::path& path, std::size_t mountCount) const;
    };
}

#endif // METEORSHIP_DEFINITION_LOADER_H
