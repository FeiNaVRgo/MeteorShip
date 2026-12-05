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

        // the turret's spells by id, one per slot; ids it doesn't know are logged
        void mountTurret(inventory::Inventory& inventory, const std::size_t mount,
                         const content::TurretDefinition& definition, const Catalog& catalog) {
            if (!inventory.setTurret(mount, definition.turret)) {
                engine::logging::warn("Failed to mount turret '{}'", definition.id);
                return;
            }
            for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
                const auto* spell = catalog.findSpell(definition.spells[slot]);
                if (!spell) {
                    engine::logging::warn("Turret '{}' references unknown spell '{}'", definition.id, definition.spells[slot]);
                    continue;
                }
                if (slot >= inventory.turretCapacity(mount) ||
                    !inventory.setSpell({inventory::SlotCollection::TurretSpell, slot, mount}, *spell)) {
                    engine::logging::warn("Turret '{}' does not have enough spell slots for its deck", definition.id);
                    return;
                }
            }
        }
    }

    Catalog Catalog::load(const content::DefinitionLoader& loader, inventory::Inventory& starting) {
        Catalog catalog;
        for (auto& definition : loader.loadSpells()) {
            catalog.spells.emplace(definition.id, definition.spell);
            if (definition.enemyOnly) continue;
            catalog.shopItems.push_back({ShopItemKind::Spell, definition.id, definition.spell.getName(), definition.price});
            // only the starter kit is in the inventory from the start; the rest is found or bought
            if (definition.starting && !starting.storeSpell(std::move(definition.spell))) {
                engine::logging::warn("Spell inventory is full; '{}' was not added", definition.id);
            }
        }

        std::size_t mount = 0;
        for (const auto& definition : loader.loadTurrets()) {
            // every turret, loaded with its spells, can be handed to enemies or bought
            inventory::Turret armed = definition.turret;
            for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
                if (const auto* spell = catalog.findSpell(definition.spells[slot])) armed.setSpell(slot, *spell);
            }
            catalog.turrets.insert_or_assign(definition.id, std::move(armed));

            if (definition.enemyOnly) continue;
            catalog.shopItems.push_back({ShopItemKind::Turret, definition.id, definition.turret.getName(), definition.price});
            if (!definition.starting) continue;
            if (mount < starting.turretMountCount()) {
                mountTurret(starting, mount++, definition, catalog);
            } else if (engine::logging::once("more turrets than mounts")) {
                engine::logging::warn("More turrets than player mounts; '{}' and later turrets are not mounted", definition.id);
            }
        }
        catalog.enemies = loader.loadEnemies();
        catalog.chunkGenerators = loader.loadChunkGenerators();
        catalog.obstacles = loader.loadObstacles();
        catalog.structures = loader.loadStructures();
        return catalog;
    }

    const inventory::Spell* Catalog::findSpell(const std::string_view id) const { return find(spells, id); }

    const inventory::Turret* Catalog::findTurret(const std::string_view id) const { return find(turrets, id); }

    const content::ObstacleDefinition* Catalog::findObstacle(const std::string_view id) const {
        const auto it = std::ranges::find(obstacles, id, &content::ObstacleDefinition::id);
        return it == obstacles.end() ? nullptr : &*it;
    }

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
