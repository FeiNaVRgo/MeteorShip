#include "game/SceneLogic/Catalog.h"

#include <algorithm>
#include <utility>

#include "game/Content/DefinitionLoader.h"
#include "engine/Utility/Log.h"

namespace ms::scene_logic {
    namespace {
        template<typename T>
        const T* find(const engine::utility::StringMap<T>& map, const std::string_view id) {
            const auto found = map.find(id);
            return found == map.end() ? nullptr : &found->second;
        }
    }

    Catalog Catalog::load(const content::DefinitionLoader& loader) {
        Catalog catalog;
        for (auto& definition : loader.loadSpells()) {
            // every copy knows what it is, so a saved run can name it
            definition.spell.setId(definition.id);
            catalog.spells.emplace(definition.id, definition.spell);
            if (definition.enemyOnly) {
                catalog.enemyOnly.insert(definition.id);
                continue;
            }
            catalog.shopItems.push_back({ShopItemKind::Spell, definition.id, definition.spell.getName(), definition.price});
            catalog.loot.addSpell(definition.id, definition.type, definition.spawn);
            catalog.playerSpells.push_back(definition.id);
            if (!definition.locked.empty()) catalog.lockedHints.insert_or_assign("spell:" + definition.id, definition.locked);
            // only the starter kit is in the inventory from the start; the rest is found or bought
            if (definition.starting) catalog.startingSpells.push_back(definition.id);
        }

        for (const auto& definition : loader.loadTurrets()) {
            // every turret, loaded with its spells, can be handed to enemies, bought or mounted
            inventory::Turret armed = definition.turret;
            armed.setId(definition.id);
            for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
                const auto* spell = catalog.findSpell(definition.spells[slot]);
                if (!spell) {
                    engine::logging::warn("Turret '{}' references unknown spell '{}'", definition.id, definition.spells[slot]);
                } else if (!armed.setSpell(slot, *spell)) {
                    engine::logging::warn("Turret '{}' does not have enough spell slots for its deck", definition.id);
                    break;
                }
            }
            catalog.turrets.insert_or_assign(definition.id, std::move(armed));

            if (definition.enemyOnly) {
                catalog.enemyOnly.insert(definition.id);
                continue;
            }
            catalog.shopItems.push_back({ShopItemKind::Turret, definition.id, definition.turret.getName(), definition.price});
            catalog.loot.addTurret(definition.id, definition.spawn);
            catalog.playerTurrets.push_back(definition.id);
            if (!definition.locked.empty()) catalog.lockedHints.insert_or_assign("turret:" + definition.id, definition.locked);
            if (definition.starting) catalog.startingTurrets.push_back(definition.id);
        }
        for (auto& table : loader.loadLootTables()) catalog.loot.addTable(std::move(table));
        catalog.enemies = loader.loadEnemies();
        for (auto& enemy : catalog.enemies) {
            if (!enemy.loot.empty()) {
                // an old "loot" list: one of its items, picked evenly, at its drop_chance
                content::LootTableDefinition table{.id = "enemy:" + enemy.id, .chance = enemy.dropChance.value_or(0.f)};
                for (const auto& id : enemy.loot) table.entries.push_back({.kind = content::LootEntry::Kind::Item, .id = id});
                enemy.lootTable = table.id;
                catalog.loot.addTable(std::move(table));
            } else if (!enemy.lootTable.empty() && !catalog.loot.hasTable(enemy.lootTable)) {
                engine::logging::warn("Enemy '{}' names unknown loot table '{}'", enemy.id, enemy.lootTable);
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
        const auto playerMay = [this](const std::string& id, const std::string_view kind) {
            if (!enemyOnly.contains(id)) return true;
            engine::logging::writeOnce<engine::logging::Level::Warn>(
                "kit enemy only " + id, "The {} '{}' is enemy_only; it isn't put in the starting kit", kind, id);
            return false;
        };
        std::size_t mount = 0;
        for (const auto& id : turrets) {
            const auto* turret = findTurret(id);
            if (!turret) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("kit turret " + id,
                                                                          "The starting kit names unknown turret '{}'", id);
                continue;
            }
            if (!playerMay(id, "turret")) continue;
            if (mount >= inventory.turretMountCount()) {
                engine::logging::writeOnce<engine::logging::Level::Warn>(
                    "kit mounts", "The starting kit has more turrets than the ship has mounts; '{}' and later are left out", id);
                break;
            }
            if (!inventory.setTurret(mount++, *turret)) engine::logging::warn("Failed to mount turret '{}'", id);
        }
        for (const auto& id : spells) {
            const auto* spell = findSpell(id);
            if (!spell) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("kit spell " + id,
                                                                          "The starting kit names unknown spell '{}'", id);
                continue;
            }
            if (!playerMay(id, "spell")) continue;
            if (!inventory.storeSpell(*spell)) {
                engine::logging::writeOnce<engine::logging::Level::Warn>(
                    "kit spells", "Spell inventory is full; '{}' and later starting spells are left out", id);
                break;
            }
        }
    }

    void Catalog::checkLoot() const {
        // what the loot tables name must exist, and be something the player may have
        const auto check = [this](const std::string& table, const content::LootEntry& entry) {
            using Kind = content::LootEntry::Kind;
            const bool spell = loot.hasSpell(entry.id);
            const bool turret = loot.hasTurret(entry.id);
            const auto problem = [&]() -> std::string {
                switch (entry.kind) {
                    case Kind::Spell: return spell ? "" : findSpell(entry.id) ? "is enemy_only" : "is no spell";
                    case Kind::Turret: return turret ? "" : findTurret(entry.id) ? "is enemy_only" : "is no turret";
                    case Kind::Item:
                        return spell || turret ? "" : findSpell(entry.id) || findTurret(entry.id) ? "is enemy_only"
                                                                                                    : "is no spell or turret";
                    case Kind::Table: return loot.hasTable(entry.id) ? "" : "is no loot table";
                    default: return "";
                }
            }();
            if (!problem.empty()) {
                engine::logging::warn("Loot table '{}': '{}' {}; that line never drops anything", table, entry.id, problem);
            }
        };
        loot.forEachTable([&](const content::LootTableDefinition& table) {
            for (const auto& entry : table.entries) check(table.id, entry);
        });
    }

    std::string_view Catalog::lockedHint(const LootDrop::Kind kind, const std::string_view id) const {
        if (kind == LootDrop::Kind::Scrap) return {};
        const auto key = std::string(kind == LootDrop::Kind::Spell ? "spell:" : "turret:") + std::string(id);
        const auto found = lockedHints.find(key);
        return found == lockedHints.end() ? std::string_view{} : std::string_view(found->second);
    }

    const inventory::Spell* Catalog::findSpell(const std::string_view id) const { return find(spells, id); }

    const inventory::Turret* Catalog::findTurret(const std::string_view id) const { return find(turrets, id); }

    const content::EnemyDefinition* Catalog::findEnemy(const std::string_view id) const {
        const auto it = std::ranges::find(enemies, id, &content::EnemyDefinition::id);
        if (it != enemies.end()) return &*it;
        if (enemies.empty()) return nullptr;
        engine::logging::writeOnce<engine::logging::Level::Warn>("wave enemy " + std::string(id),
                                                 "Waves ask for unknown enemy '{}'; spawning '{}' instead", id,
                                                 enemies.front().id);
        return &enemies.front();
    }
}
