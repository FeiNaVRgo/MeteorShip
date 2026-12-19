#include "game/Content/Catalog.h"

#include <algorithm>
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
        items[kind].insert_or_assign(
            definition.id, Entry{.item = std::move(item), .enemyOnly = definition.enemyOnly, .locked = definition.locked});
    }

    void Catalog::add(content::SpellDefinition definition) {
        addItem(definition, std::move(definition.spell), std::move(definition.type));
    }

    void Catalog::add(content::TurretDefinition definition) {
        // every turret, loaded with its spells, can be handed to enemies, bought or mounted
        auto& turret = definition.turret;
        for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
            const auto* spell = findSpell(definition.spells[slot]);
            if (!spell) {
                engine::log::warn("Turret '{}' references unknown spell '{}'", definition.id, definition.spells[slot]);
            } else if (!turret.setSpell(slot, *spell)) {
                engine::log::warn("Turret '{}' does not have enough spell slots for its deck", definition.id);
                break;
            }
        }
        addItem(definition, std::move(turret));
    }

    Catalog Catalog::load(const content::DefinitionLoader& loader) {
        Catalog catalog;
        for (auto& definition : loader.loadSpells()) catalog.add(std::move(definition));
        for (auto& definition : loader.loadTurrets()) catalog.add(std::move(definition));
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

    void Catalog::equip(inventory::Inventory& inventory, const std::vector<std::string>& turrets,
                        const std::vector<std::string>& spells) const {
        const auto put = [&](const inventory::ItemKind kind, const std::vector<std::string>& ids) {
            const std::string name(inventory::nameOf(kind));
            for (const auto& id : ids) {
                const auto* entry = findEntry(kind, id);
                if (!entry) {
                    engine::log::writeOnce<engine::log::Level::Warn>("kit " + name + " " + id,
                                                                     "The starting kit names unknown {} '{}'", name, id);
                } else if (entry->enemyOnly) {
                    engine::log::writeOnce<engine::log::Level::Warn>(
                        "kit enemy only " + name + " " + id,
                        "The {} '{}' is enemy_only; it isn't put in the starting kit", name, id);
                } else if (!inventory.store(entry->item)) {
                    engine::log::writeOnce<engine::log::Level::Warn>(
                        "kit full " + name, "The starting kit has more {}s than fit; '{}' and later are left out", name, id);
                    break;
                }
            }
        };
        put(inventory::ItemKind::Turret, turrets);
        put(inventory::ItemKind::Spell, spells);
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
                                                                                                         : "is no spell or turret";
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
        const auto found = items[kind].find(id);
        return found == items[kind].end() ? nullptr : &found->second;
    }

    std::string_view Catalog::lockedHint(const inventory::ItemKind kind, const std::string_view id) const {
        const auto* entry = findEntry(kind, id);
        return entry ? std::string_view(entry->locked) : std::string_view{};
    }

    const inventory::Item* Catalog::find(const inventory::ItemKind kind, const std::string_view id) const {
        const auto* entry = findEntry(kind, id);
        return entry ? &entry->item : nullptr;
    }

    const inventory::Spell* Catalog::findSpell(const std::string_view id) const {
        const auto* item = find(inventory::ItemKind::Spell, id);
        return item ? item->spell() : nullptr;
    }

    const inventory::Turret* Catalog::findTurret(const std::string_view id) const {
        const auto* item = find(inventory::ItemKind::Turret, id);
        return item ? item->turret() : nullptr;
    }

    const content::EnemyDefinition* Catalog::findEnemy(const std::string_view id) const {
        const auto it = std::ranges::find(enemies, id, &content::EnemyDefinition::id);
        if (it != enemies.end()) return &*it;
        if (enemies.empty()) return nullptr;
        engine::log::writeOnce<engine::log::Level::Warn>("wave enemy " + std::string(id),
                                                 "Waves ask for unknown enemy '{}'; spawning '{}' instead", id,
                                                 enemies.front().id);
        return &enemies.front();
    }
}
