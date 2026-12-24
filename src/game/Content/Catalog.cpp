#include "game/Content/Catalog.h"

#include <algorithm>
#include <format>
#include <utility>

#include "game/Content/DefinitionLoader.h"
#include "engine/Core/Log.h"

namespace ms::content {
    void Catalog::addItem(const content::ItemDefinition& definition, inventory::Item item, std::string type) {
        const auto kind = item.kind();
        // every copy knows what it is, so a saved run can name it
        item.setId(definition.id);
        if (!definition.enemyOnly) {
            shopItems.push_back({kind, definition.id, item.getName(), definition.price});
            loot.addItem({kind, definition.id}, definition.spawn, std::move(type));
            playerItems[kind].push_back(definition.id);
            // only the starter kit is in the inventory from the start; the rest is found or bought
            if (definition.starting) startingItems[kind].push_back(definition.id);
        }
        entries[kind].insert_or_assign(
            definition.id, Entry{.item = std::move(item), .enemyOnly = definition.enemyOnly, .locked = definition.locked});
    }

    Catalog Catalog::load(const content::DefinitionLoader& loader) {
        Catalog catalog;
        loader.loadItems(catalog);
        for (auto& table : loader.loadLootTables()) catalog.loot.addTable(std::move(table));
        catalog.enemies = loader.loadEnemies();
        for (auto& enemy : catalog.enemies) {
            if (!enemy.loot.empty()) {
                // an old "loot" list: one of its items, picked evenly, at its drop_chance
                content::LootTableDefinition table{.id = "enemy:" + enemy.id, .chance = enemy.dropChance.value_or(0.f)};
                for (const auto& id : enemy.loot) table.entries.push_back({.kind = content::LootEntry::Kind::ItemId, .id = id});
                enemy.lootTable = table.id;
                catalog.loot.addTable(std::move(table));
            } else if (!enemy.lootTable.empty() && !catalog.loot.hasTable(enemy.lootTable)) {
                engine::log::warn("Enemy '{}' names unknown loot table '{}'", enemy.id, enemy.lootTable);
            }
        }
        catalog.checkLoot();
        catalog.shapePowers = loader.loadShapePowers();
        catalog.chunkGenerators = loader.loadChunkGenerators();
        // the body kinds and the pilots are defined in Lua; this runs scripts/lua/bodies
        // and scripts/lua/pilots, once
        (void)loader.loadBodies();
        (void)loader.loadPilots();
        loader.loadUnlockRules();
        loader.loadAchievements();
        catalog.structures = loader.loadStructures();
        return catalog;
    }

    void Catalog::equip(inventory::Inventory& inventory, const inventory::Kit& kit) const {
        for (const auto kind : inventory::AllItemKinds) {
            const auto name = inventory::nameOf(kind);
            const auto warnOnce = [name]<typename... Args>(const std::string_view about, std::format_string<Args...> text, Args&&... args) {
                engine::log::writeOnce<engine::log::Level::Warn>(std::format("kit {} {}", name, about), text, std::forward<Args>(args)...);
            };
            for (const auto& id : kit[kind]) {
                const auto* entry = findEntry(kind, id);
                if (!entry) {
                    warnOnce(id, "The starting kit names unknown {} '{}'", name, id);
                } else if (entry->enemyOnly) {
                    warnOnce("enemy only " + id, "The {} '{}' is enemy_only; it isn't put in the starting kit", name, id);
                } else if (!inventory.takesAnother(kind, id)) {
                    warnOnce("twice " + id, "The starting kit has {} '{}' twice; the ship takes one", name, id);
                } else if (!inventory.store(entry->item)) {
                    warnOnce("full", "The starting kit has more {}s than fit; '{}' and later are left out", name, id);
                    break;
                }
            }
        }
    }

    void Catalog::checkLoot() const {
        // what the loot tables name must exist, and be something the player may have
        const auto check = [this](const std::string& table, const content::LootEntry& entry) {
            using Kind = content::LootEntry::Kind;
            const auto problem = [&]() -> std::string {
                switch (entry.kind) {
                    case Kind::Item:
                        if (loot.hasItem(entry.item, entry.id)) return "";
                        return find(entry.item, entry.id) ? "is enemy_only" : "is no " + std::string(inventory::nameOf(entry.item));
                    case Kind::ItemId: {
                        const auto anyKind = [](const auto& has) { return std::ranges::any_of(inventory::AllItemKinds, has); };
                        if (anyKind([&](const auto kind) { return loot.hasItem(kind, entry.id); })) return "";
                        return anyKind([&](const auto kind) { return find(kind, entry.id) != nullptr; }) ? "is enemy_only"
                                                                                                         : "is no " + inventory::itemKindList();
                    }
                    case Kind::Table: return loot.hasTable(entry.id) ? "" : "is no loot table";
                    default: return "";
                }
            }();
            if (!problem.empty()) {
                engine::log::warn("Loot table '{}': '{}' {}; that line never drops anything", table, entry.id, problem);
            }
        };
        loot.forEachTable([&](const content::LootTableDefinition& table) {
            for (const auto& entry : table.entries) check(table.id, entry);
        });
    }

    const Catalog::Entry* Catalog::findEntry(const inventory::ItemKind kind, const std::string_view id) const {
        const auto found = entries[kind].find(id);
        return found == entries[kind].end() ? nullptr : &found->second;
    }

    std::string_view Catalog::lockedHint(const inventory::ItemKind kind, const std::string_view id) const {
        const auto* entry = findEntry(kind, id);
        return entry ? std::string_view(entry->locked) : std::string_view{};
    }

    const inventory::Item* Catalog::find(const inventory::ItemKind kind, const std::string_view id) const {
        const auto* entry = findEntry(kind, id);
        return entry ? &entry->item : nullptr;
    }

    const content::EnemyDefinition* Catalog::findEnemy(const std::string_view id) const {
        const auto it = std::ranges::find(enemies, id, &content::EnemyDefinition::id);
        return it == enemies.end() ? nullptr : &*it;
    }

    const content::StructureDefinition* Catalog::findStructure(const std::string_view id) const {
        const auto it = std::ranges::find(structures, id, &content::StructureDefinition::id);
        return it == structures.end() ? nullptr : &*it;
    }
}
