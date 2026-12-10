#ifndef METEORSHIP_DEFINITION_LOADER_H
#define METEORSHIP_DEFINITION_LOADER_H

// Reads the spell, turret and enemy definitions from assets/entities/<kind>/*.json, the
// loot tables from assets/loot/*.json, the
// chunk generators from assets/chunks/*.json, the structures from assets/structures/*.json
// and the ship files, and runs the body kinds' and pilots' scripts. A broken definition is
// logged and skipped; the rest load. A turret without an "icon" gets a sprite drawn from
// its stats by draw_turret in scripts/lua/turrets/look.lua.

#include <filesystem>
#include <string>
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
        // not const: turrets add the sprites drawn for them
        engine::utility::AssetManager& assets;

    public:
        DefinitionLoader(engine::scripting::ScriptManager& scripts, engine::utility::AssetManager& assets)
            : scripts(scripts), assets(assets) {}

        [[nodiscard]] std::vector<SpellDefinition> loadSpells() const;
        [[nodiscard]] std::vector<TurretDefinition> loadTurrets() const;
        [[nodiscard]] std::vector<EnemyDefinition> loadEnemies() const;
        // assets/loot/*.json (CUSTOM_ENTITIES.md, Loot tables); ids they name are checked by the Catalog
        [[nodiscard]] std::vector<LootTableDefinition> loadLootTables() const;
        [[nodiscard]] std::vector<ChunkGeneratorDefinition> loadChunkGenerators() const;
        // Runs every script in scripts/lua/bodies (body kinds, defined with bodies.define;
        // see Scripting/Bodies.h), each once, and returns every kind defined by then, by
        // id. A script that fails is logged and skipped.
        [[nodiscard]] std::vector<std::string> loadBodies() const;
        // Runs every script in scripts/lua/pilots (pilots, defined with pilots.define; see
        // Scripting/Pilots.h) the same way, and returns every pilot defined by then, in the
        // order they were first defined.
        [[nodiscard]] std::vector<std::string> loadPilots() const;
        // Runs every script in scripts/lua/unlocks (unlock rules, unlocks.rule) the same way.
        void loadUnlockRules() const;
        // Runs every script in scripts/lua/achievements (Steam achievements, achievements.define).
        void loadAchievements() const;
        // ui.screen (Scripting/ScreenRegistry.h) and scripts/lua/ui/*.lua: the XML screens' scripts
        void loadScreens() const;
        [[nodiscard]] std::vector<StructureDefinition> loadStructures() const;

        // Throws std::runtime_error naming the file and field when it is missing or wrong.
        [[nodiscard]] ShipDefinition loadShip(const std::filesystem::path& path, std::size_t mountCount) const;
    };
}

#endif // METEORSHIP_DEFINITION_LOADER_H
