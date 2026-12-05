#ifndef METEORSHIP_CATALOG_H
#define METEORSHIP_CATALOG_H

// Everything the definition files describe, by id: the spells, the turrets (with
// their spells loaded, ready to hand to enemies or sell), the enemies, the obstacles,
// the chunk generators and the structures, plus what the shop can offer.

#include <string>
#include <string_view>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Inventory/Inventory.h"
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
        std::vector<content::ObstacleDefinition> obstacles;
        std::vector<content::StructureDefinition> structures;
        std::vector<ShopItem> shopItems;

    public:
        // Loads every definition. Spells and turrets that aren't enemy_only also go into
        // `starting`: spells into free slots, turrets onto the mounts in file order.
        static Catalog load(const content::DefinitionLoader& loader, inventory::Inventory& starting);

        [[nodiscard]] const inventory::Spell* findSpell(std::string_view id) const;
        [[nodiscard]] const inventory::Turret* findTurret(std::string_view id) const;
        // the enemy by id; an unknown id gets the first enemy (logged once), and nullptr
        // only when there are no enemies at all
        [[nodiscard]] const content::EnemyDefinition* findEnemy(std::string_view id) const;

        // the obstacle by id, or nullptr
        [[nodiscard]] const content::ObstacleDefinition* findObstacle(std::string_view id) const;

        [[nodiscard]] const std::vector<content::EnemyDefinition>& getEnemies() const { return enemies; }
        [[nodiscard]] const std::vector<content::StructureDefinition>& getStructures() const { return structures; }
        [[nodiscard]] const std::vector<content::ObstacleDefinition>& getObstacles() const { return obstacles; }
        [[nodiscard]] const std::vector<content::ChunkGeneratorDefinition>& getChunkGenerators() const {
            return chunkGenerators;
        }
        [[nodiscard]] const std::vector<ShopItem>& getShopItems() const { return shopItems; }
    };
}

#endif //METEORSHIP_CATALOG_H
