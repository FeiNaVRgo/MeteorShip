#ifndef METEORSHIP_CATALOG_H
#define METEORSHIP_CATALOG_H

// Everything the definition files describe, by id: the spells, the turrets (with
// their spells loaded, ready to hand to enemies or sell), the enemies, the chunk
// generators, the structures and the loot tables, plus what the shop can offer. Body kinds live in Lua
// (bodies.kinds); loading the catalog runs their scripts.

#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Inventory/Inventory.h"
#include "game/SceneLogic/Loot.h"
#include "game/SceneLogic/Shop.h"
#include "engine/Utility/StringMap.h"

namespace ms::content {
    class DefinitionLoader;
}

namespace ms::scene_logic {
    class Catalog {
        engine::utility::StringMap<inventory::Spell> spells;
        engine::utility::StringMap<inventory::Turret> turrets;
        std::vector<content::EnemyDefinition> enemies;
        std::vector<content::ChunkGeneratorDefinition> chunkGenerators;
        std::vector<content::StructureDefinition> structures;
        std::vector<ShopItem> shopItems;
        // what the definition files mark "starting", in file order: the kit of a pilot
        // without a loadout of its own
        std::vector<std::string> startingTurrets;
        std::vector<std::string> startingSpells;
        std::set<std::string, std::less<>> enemyOnly; // spell and turret ids
        // assets/loot, and the spells and turrets "any" lines pick from
        LootTables loot;
        // the spells and turrets the player can have (not enemy_only), in file order
        std::vector<std::string> playerSpells;
        std::vector<std::string> playerTurrets;
        // "locked": how each locked one is unlocked, by "spell:<id>" / "turret:<id>"
        engine::utility::StringMap<std::string> lockedHints;

        // logs what the loot tables name that the player can't get
        void checkLoot() const;

    public:
        // Loads every definition, and runs the body kinds' and the pilots' scripts.
        static Catalog load(const content::DefinitionLoader& loader);

        // Puts a starting kit into an empty inventory: the turrets, each with the spells its
        // file gives it, onto the mounts in order, and the spells into free slots. Ids it
        // doesn't know, enemy_only items and what doesn't fit are logged and left out.
        void equip(inventory::Inventory& inventory, const std::vector<std::string>& turrets,
                   const std::vector<std::string>& spells) const;
        // the kit the definition files mark "starting"
        [[nodiscard]] const std::vector<std::string>& getStartingTurrets() const { return startingTurrets; }
        [[nodiscard]] const std::vector<std::string>& getStartingSpells() const { return startingSpells; }

        [[nodiscard]] const inventory::Spell* findSpell(std::string_view id) const;
        [[nodiscard]] const inventory::Turret* findTurret(std::string_view id) const;
        // the enemy by id; an unknown id gets the first enemy (logged once), and nullptr
        // only when there are no enemies at all
        [[nodiscard]] const content::EnemyDefinition* findEnemy(std::string_view id) const;

        [[nodiscard]] const std::vector<content::EnemyDefinition>& getEnemies() const { return enemies; }
        [[nodiscard]] const std::vector<content::StructureDefinition>& getStructures() const { return structures; }
        [[nodiscard]] const std::vector<content::ChunkGeneratorDefinition>& getChunkGenerators() const {
            return chunkGenerators;
        }
        [[nodiscard]] const std::vector<ShopItem>& getShopItems() const { return shopItems; }
        // every loot table, enemies' "loot" lists among them (as "enemy:<id>")
        [[nodiscard]] const LootTables& getLoot() const { return loot; }
        // the spells and turrets the player can have, in file order (the collection's)
        [[nodiscard]] const std::vector<std::string>& getPlayerSpells() const { return playerSpells; }
        [[nodiscard]] const std::vector<std::string>& getPlayerTurrets() const { return playerTurrets; }
        // a spell's or turret's "locked" hint; empty when it is open from the start
        [[nodiscard]] std::string_view lockedHint(LootDrop::Kind kind, std::string_view id) const;
    };
}

#endif //METEORSHIP_CATALOG_H
