#ifndef METEORSHIP_CATALOG_H
#define METEORSHIP_CATALOG_H

// Everything the definition files describe, by id: the items of every kind (as they are handed
// out: a turret with its spells loaded, ready for an enemy or the shop), the enemies, the chunk
// generators, the structures and the loot tables, plus what the shop can offer. Body kinds live
// in Lua (bodies.kinds); loading the catalog runs their scripts.

#include <concepts>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Content/ShapePower.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Inventory/ItemKind.h"
#include "game/Items/ItemType.h"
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
        inventory::PerItemKind<engine::core::StringMap<Entry>> entries; // by id
        // the ones the player can have (not enemy_only), in file order
        inventory::PerItemKind<std::vector<std::string>> playerItems;
        // what the definition files mark "starting", in file order: the kit of a pilot
        // without a loadout of its own
        inventory::Kit startingItems;
        std::vector<content::EnemyDefinition> enemies;
        std::vector<content::ChunkGeneratorDefinition> chunkGenerators;
        std::vector<content::StructureDefinition> structures;
        std::vector<run::ShopItem> shopItems;
        // assets/loot, and the items "any" lines pick from
        run::LootTables loot;
        std::vector<content::ShapePower> shapePowers;

        [[nodiscard]] const Entry* findEntry(inventory::ItemKind kind, std::string_view id) const;
        // what add does for every kind; type: the file's "type", for loot tables that ask for one
        void addItem(const content::ItemDefinition& definition, inventory::Item item, std::string type = {});
        // logs what the loot tables name that the player can't get
        void checkLoot() const;

    public:
        // Loads every definition, and runs the body kinds' and the pilots' scripts.
        static Catalog load(const content::DefinitionLoader& loader);

        // One more item, of any kind (its descriptor's Definition): to be found, and unless it is
        // enemy_only, sold, dropped and collected. What it names (a turret, its spells) is looked
        // up here, so add that before it.
        template<std::derived_from<content::ItemDefinition> Definition>
        void add(Definition definition) {
            using Type = items::ItemType<decltype(definition.item)>;
            if constexpr (requires { Type::resolve(definition, *this); }) Type::resolve(definition, *this);
            std::string type;
            if constexpr (requires { typename Type::Types; }) type = std::move(definition.type);
            addItem(definition, std::move(definition.item), std::move(type));
        }

        // Puts a starting kit into an empty inventory: each kind's items into its slots, in order
        // (the turrets with the spells their files give them). Ids it doesn't know, enemy_only
        // items and what the ship can't take are logged and left out.
        void equip(inventory::Inventory& inventory, const inventory::Kit& kit) const;
        // the kit the definition files mark "starting"
        [[nodiscard]] const inventory::Kit& getStartingItems() const { return startingItems; }

        // the item by its kind and id, or nullptr (enemy_only ones too)
        [[nodiscard]] const inventory::Item* find(inventory::ItemKind kind, std::string_view id) const;
        [[nodiscard]] const inventory::Item* find(const inventory::ItemRef& item) const { return find(item.kind, item.id); }
        // the same as the T it is: find<inventory::Turret>("repeater")
        template<inventory::ItemClass T>
        [[nodiscard]] const T* find(const std::string_view id) const {
            const auto* item = find(inventory::kindOf<T>, id);
            return item ? item->template as<T>() : nullptr;
        }
        // the enemy by id, or nullptr
        [[nodiscard]] const content::EnemyDefinition* findEnemy(std::string_view id) const;

        [[nodiscard]] const std::vector<content::EnemyDefinition>& getEnemies() const { return enemies; }
        [[nodiscard]] const std::vector<content::StructureDefinition>& getStructures() const { return structures; }
        // nullptr when there is none with that id
        [[nodiscard]] const content::StructureDefinition* findStructure(std::string_view id) const;
        [[nodiscard]] const std::vector<content::ChunkGeneratorDefinition>& getChunkGenerators() const {
            return chunkGenerators;
        }
        [[nodiscard]] const std::vector<run::ShopItem>& getShopItems() const { return shopItems; }
        // every loot table, enemies' "loot" lists among them (as "enemy:<id>")
        [[nodiscard]] const run::LootTables& getLoot() const { return loot; }
        // what the reactor's shapes do, origin by origin, the smallest shape first
        [[nodiscard]] const std::vector<content::ShapePower>& getShapePowers() const { return shapePowers; }
        // the items the player can have, in file order (the collection's)
        [[nodiscard]] const std::vector<std::string>& getPlayerItems(const inventory::ItemKind kind) const {
            return playerItems[kind];
        }
        // an item's "locked" hint; empty when it is open from the start
        [[nodiscard]] std::string_view lockedHint(inventory::ItemKind kind, std::string_view id) const;
    };
}

#endif //METEORSHIP_CATALOG_H
