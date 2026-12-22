#ifndef METEORSHIP_DEFINITION_LOADER_H
#define METEORSHIP_DEFINITION_LOADER_H

// Reads the items' and the enemies' definitions from assets/entities/<kind>/*.json, the loot
// tables from assets/loot/*.json, the chunk generators from assets/chunks/*.json, the
// structures from assets/structures/*.json and the ship files, and runs the body kinds' and
// pilots' scripts. A broken definition is logged and skipped; the rest load. What an item's file
// says beyond what every item's does is read by its kind's descriptor (game/Items).

#include <filesystem>
#include <string>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Content/LoadContext.h"
#include "game/Content/ShapePower.h"
#include "game/Inventory/ItemKind.h"

namespace ms::content {
    class Catalog;

    // What a ship's file says, without its Lua parts (no script runs): for showing the ship.
    // Throws as DefinitionLoader::loadShip does.
    [[nodiscard]] ShipDefinition readShip(const std::filesystem::path& path);

    class DefinitionLoader {
        LoadContext context;

    public:
        DefinitionLoader(engine::scripting::ScriptManager& scripts, engine::assets::AssetManager& assets)
            : context{.scripts = scripts, .assets = assets} {}

        // Adds every item there is to the catalog, kind by kind (inventory::ItemTypes), from
        // assets/entities/spells, turrets...
        void loadItems(Catalog& catalog) const;
        // Adds one, from what a file of that kind would say. Throws std::runtime_error naming the
        // file and field when something in it is wrong.
        void loadItem(Catalog& catalog, inventory::ItemKind kind, const engine::files::json::Reader& file) const;
        [[nodiscard]] std::vector<EnemyDefinition> loadEnemies() const;
        // assets/loot/*.json (CUSTOM_ENTITIES.md, Loot tables); ids they name are checked by the Catalog
        [[nodiscard]] std::vector<LootTableDefinition> loadLootTables() const;
        // assets/reactor/*.json: what the reactor's shapes do (ShapePower.h), origin by origin, the
        // smallest shape first; one per origin and number of corners
        [[nodiscard]] std::vector<ShapePower> loadShapePowers() const;
        [[nodiscard]] std::vector<ChunkGeneratorDefinition> loadChunkGenerators() const;
        // Runs every script in scripts/lua/bodies (body kinds, defined with bodies.define;
        // see World/Bodies.h), each once, and returns every kind defined by then, by
        // id. A script that fails is logged and skipped.
        [[nodiscard]] std::vector<std::string> loadBodies() const;
        // Runs every script in scripts/lua/pilots (pilots, defined with pilots.define; see
        // Pilots/Pilots.h) the same way, and returns every pilot defined by then, in the
        // order they were first defined.
        [[nodiscard]] std::vector<std::string> loadPilots() const;
        // Runs every script in scripts/lua/unlocks (unlock rules, unlocks.rule) the same way.
        void loadUnlockRules() const;
        // Runs every script in scripts/lua/achievements (Steam achievements, achievements.define).
        void loadAchievements() const;
        // ui.controller (ui/Lua/UiRegistry.h) and scripts/lua/ui/*.lua: the views' controllers
        void loadScreens() const;
        [[nodiscard]] std::vector<StructureDefinition> loadStructures() const;

        // Throws std::runtime_error naming the file and field when it is missing or wrong.
        [[nodiscard]] ShipDefinition loadShip(const std::filesystem::path& path, std::size_t mountCount) const;
    };
}

#endif // METEORSHIP_DEFINITION_LOADER_H
