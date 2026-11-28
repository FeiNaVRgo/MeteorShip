#ifndef METEORSHIP_CUSTOM_ENTITY_LOADER_H
#define METEORSHIP_CUSTOM_ENTITY_LOADER_H

#include <boost/json.hpp>

#include <memory>
#include <string>
#include <vector>

#include "Components/BehaviorTree.h"
#include "ECS/ECS.h"
#include "Inventory/Spell.h"
#include "Inventory/Turret.h"

namespace ms {
    class Game;
    class World;
}

namespace ms::utility {
    struct CustomSpellDefinition {
        std::string id;
        inventory::Spell spell;
        bool enemyOnly = false;        // JSON "enemy_only": kept out of the player's inventory
    };

    struct CustomTurretDefinition {
        std::string id;
        inventory::Turret turret;
        std::vector<std::string> spells;
        bool enemyOnly = false;        // JSON "enemy_only": never mounted on the player
        std::string fireSound = "shoot"; // JSON "fire_sound", a file in assets/sounds
        float fireVolume = 0.4f;       // JSON "fire_volume", 0..1
    };

    struct CustomEnemyDefinition {
        std::string id;
        std::string name;
        std::string sprite;
        std::string behaviorTree;
        boost::json::object parameters;
        float health = 30.f;
        float drag = 0.f;              // JSON "drag", per second
        float maxAcceleration = 0.f;   // JSON "max_acceleration", px/s per second
        float contactDamage = 10.f;    // JSON "contact_damage"
        int score = 10;                // JSON "score"
        std::vector<std::string> turrets; // JSON "turrets": turret ids the enemy fires
        float fireRange = 320.f;       // JSON "fire_range", px
        std::string deathSound = "explosion"; // JSON "death_sound", a file in assets/sounds
        float dropChance = 0.f;        // JSON "drop_chance", 0..1
        std::vector<std::string> loot; // JSON "loot": spell ids, one is picked per drop
    };

    class CustomEntityLoader {
        Game& game;

    public:
        explicit CustomEntityLoader(Game& game) : game(game) {}

        [[nodiscard]] std::vector<CustomSpellDefinition> loadSpells() const;
        [[nodiscard]] std::vector<CustomTurretDefinition> loadTurrets() const;
        [[nodiscard]] std::vector<CustomEnemyDefinition> loadEnemies() const;

        static components::BehaviorTree createEnemyBehaviorTree(
            Game& game, const std::shared_ptr<World>& world, ecs::Entity entity,
            const std::string& behaviorTree, const boost::json::object& parameters);
    };
}

#endif // METEORSHIP_CUSTOM_ENTITY_LOADER_H
