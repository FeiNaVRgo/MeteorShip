#ifndef METEORSHIP_CATALOG_H
#define METEORSHIP_CATALOG_H

// Everything the definition files describe, by id: the spells, the turrets (with
// their spells loaded, ready to hand to enemies or sell), the enemies, the chunk
// generators, the structures and the loot tables, plus what the shop can offer. Body kinds live in Lua
// (bodies.kinds); loading the catalog runs their scripts.

#include <string>
#include <string_view>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Inventory/ItemKind.h"
#include "game/Run/Loot.h"
#include "game/Run/Shop.h"
#include "engine/Core/StringMap.h"

namespace ms::content {
    class DefinitionLoader;
}

namespace ms::content {
    class Catalog {
        struct Entry {
            inventory::Item item; // as it is handed out: a turret with its spells loaded
            bool enemyOnly = false;
            std::string locked;   // how it is unlocked; empty when it is open from the start
        };
        inventory::PerItemKind<engine::core::StringMap<Entry>> items; // by id
        // the ones the player can have (not enemy_only), in file order
        inventory::PerItemKind<std::vector<std::string>> playerItems;
        // what the definition files mark "starting", in file order: the kit of a pilot
        // without a loadout of its own
        inventory::PerItemKind<std::vector<std::string>> startingItems;
        std::vector<content::EnemyDefinition> enemies;
        std::vector<content::ChunkGeneratorDefinition> chunkGenerators;
        std::vector<content::StructureDefinition> structures;
        std::vector<run::ShopItem> shopItems;
        // assets/loot, and the spells and turrets "any" lines pick from
        run::LootTables loot;

        [[nodiscard]] const Entry* findEntry(inventory::ItemKind kind, std::string_view id) const;
        // what add does for every kind; type: a spell's, for loot tables that ask for one
        void addItem(const content::ItemDefinition& definition, inventory::Item item, std::string type = {});
        // logs what the loot tables name that the player can't get
        void checkLoot() const;

    public:
        // Loads every definition, and runs the body kinds' and the pilots' scripts.
        static Catalog load(const content::DefinitionLoader& loader);

        // One more spell or turret: to be found, and unless it is enemy_only, sold, dropped and
        // collected. A turret gets the spells its file names, so add those before it.
        void add(content::SpellDefinition definition);
        void add(content::TurretDefinition definition);

        // Puts a starting kit into an empty inventory: the turrets, each with the spells its
        // file gives it, onto the mounts in order, and the spells into free slots. Ids it
        // doesn't know, enemy_only items and what doesn't fit are logged and left out.
        void equip(inventory::Inventory& inventory, const std::vector<std::string>& turrets,
                   const std::vector<std::string>& spells) const;
        // the kit the definition files mark "starting"
        [[nodiscard]] const std::vector<std::string>& getStartingItems(const inventory::ItemKind kind) const {
            return startingItems[kind];
        }

        // the item by its kind and id, or nullptr (enemy_only ones too)
        [[nodiscard]] const inventory::Item* find(inventory::ItemKind kind, std::string_view id) const;
        [[nodiscard]] const inventory::Item* find(const inventory::ItemRef& item) const { return find(item.kind, item.id); }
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
        [[nodiscard]] const std::vector<run::ShopItem>& getShopItems() const { return shopItems; }
        // every loot table, enemies' "loot" lists among them (as "enemy:<id>")
        [[nodiscard]] const run::LootTables& getLoot() const { return loot; }
        // the items the player can have, in file order (the collection's)
        [[nodiscard]] const std::vector<std::string>& getPlayerItems(const inventory::ItemKind kind) const {
            return playerItems[kind];
        }
        // an item's "locked" hint; empty when it is open from the start
        [[nodiscard]] std::string_view lockedHint(inventory::ItemKind kind, std::string_view id) const;
    };
}

#endif //METEORSHIP_CATALOG_H
