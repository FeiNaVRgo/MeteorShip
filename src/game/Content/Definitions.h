#ifndef METEORSHIP_DEFINITIONS_H
#define METEORSHIP_DEFINITIONS_H

// What the game's JSON files describe, after loading (see DefinitionLoader and
// CUSTOM_ENTITIES.md). Each field notes its JSON key.

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "game/Components/Damage.h"
#include "game/Components/Enemy.h"
#include "game/Components/HealthBar.h"
#include "engine/Components/Light.h"
#include "game/Components/Pickup.h"
#include "game/Components/Player.h"
#include "game/Content/ActionTable.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

namespace ms::content {
    struct SpellDefinition {
        std::string id;
        inventory::Spell spell;
        bool enemyOnly = false;        // "enemy_only": kept out of the player's inventory
        bool starting = false;         // "starting": in the inventory when a run starts
        static constexpr int DefaultPrice = 25;
        int price = DefaultPrice;      // "price": scrap in the shop; -1 keeps it out of the shop
    };

    struct TurretDefinition {
        std::string id;
        inventory::Turret turret;
        std::vector<std::string> spells; // "spells": spell ids, one per slot
        bool enemyOnly = false;        // "enemy_only": never mounted on the player
        bool starting = false;         // "starting": mounted when a run starts
        static constexpr int DefaultPrice = 80;
        int price = DefaultPrice;      // "price": scrap in the shop; -1 keeps it out of the shop
    };

    struct EnemyDefinition {
        std::string id;
        std::string name;
        std::string sprite;
        std::string behaviorTree;      // "behavior_tree": an XML file
        boost::json::object parameters; // "parameters": handed to the tree's Lua nodes
        float health = 30.f;
        float drag = 0.f;              // per second
        float maxAcceleration = 0.f;   // "max_acceleration", px/s per second
        float contactDamage = 10.f;    // "contact_damage"
        int score = 10;
        std::vector<std::string> turrets; // turret ids the enemy fires
        float fireRange = 320.f;       // "fire_range", px; how close auto fire waits for
        bool autoFire = true;          // "auto_fire": false leaves firing to the behavior tree / Lua
        float farDistance = 5.f;       // "far_distance", screens: left behind past this
        bool removeWhenFar = false;    // "when_far": "return" (default) or "remove"
        float dropChance = 0.f;        // "drop_chance", 0..1
        std::vector<std::string> loot; // spell ids, one is picked per drop
        int scrap = 5;                 // dropped on every kill, spent in the shop
        // "collision_shape" and "hitboxes" (see ShapeJson.h); empty = the sprite's rectangle
        std::vector<sf::Vector2f> collisionShape;
        std::vector<sf::FloatRect> hitboxes;
        std::optional<engine::components::Light> light; // "light": a light it carries
        std::shared_ptr<const ActionTable> effects; // "effects": replaces actions.json per action
        float glow = 0.f;                       // "glow": how much it glows and blooms (0-4)
        float scale = 1.f;                      // "scale": its size (sprite, outline, hitboxes)
        std::optional<sf::Color> color;         // "color": a tint over its sprite
        // "behavior": on_spawn / on_death / on_contact, Lua functions from its "script"
        std::shared_ptr<const components::EnemyHooks> hooks;
        // "behavior": on_damage, attached as a components::OnDamage
        std::function<void(components::DamageContext&)> onDamage;
        // "health_bar": false, or { "width", "height", "above", "color", "low_color",
        // "low_below", "always" }; nullopt: the default bar
        std::optional<components::HealthBar> healthBar;
        std::optional<components::Resistances> resistances; // "resistances": damage multipliers by type
    };

    // assets/ships/player_ship.json
    struct ShipDefinition {
        std::string sprite = "JetFighter-Var3-Spritesheet";
        // "thrust", "reverse_thrust", "turn_rate", "max_speed", and "controller": a Lua
        // function from "script" that flies the ship instead of W/A/S/D
        components::Player handling;
        float drag = 1.2f;
        float health = 100.f;
        float invulnerabilityTime = 0.75f; // "invulnerability_time", seconds
        std::vector<sf::Vector2f> turretMounts; // "turret_mounts": [{ "x", "y" }], from the sprite's top-left
        std::vector<sf::Vector2f> collisionShape;
        std::vector<sf::FloatRect> hitboxes;
        std::optional<engine::components::Light> light; // "light": a light it carries
        std::shared_ptr<const ActionTable> effects; // "effects": replaces actions.json per action
        float glow = 0.f;                       // "glow": how much it glows and blooms (0-4)
        std::optional<components::Resistances> resistances; // "resistances": damage multipliers by type
        // "behavior": { "on_damage": ... } from "script": shields, a second life...
        std::function<void(components::DamageContext&)> onDamage;
        // "pickups": { "radius", "magnet_radius", "magnet_speed", "blink_time" }
        components::PickupTuning pickups;
    };

    // assets/chunks/*.json: one kind of chunk the world can generate (CUSTOM_ENTITIES.md,
    // Chunk generators). Each chunk picks one of those that fit its distance, by weight.
    struct ChunkGeneratorDefinition {
        std::string id;
        float weight = 1.f;   // "weight": how often it is picked, against the others that fit
        int minDistance = 0;  // "min_distance": at least this many chunks from where the run starts
        int maxDistance = -1; // "max_distance": at most this many; -1 for no limit
        std::string script;   // "script"
        std::string generate; // "generate": the Lua function that fills the chunk; none leaves it empty

        [[nodiscard]] bool fits(const int distance) const {
            return weight > 0.f && distance >= minDistance && (maxDistance < 0 || distance <= maxDistance);
        }
    };

    // assets/entities/obstacles/*.json: something solid lying in space, a lumpy rock
    // outline in one colour (CUSTOM_ENTITIES.md, Obstacles). Health and scrap grow with
    // the area of the rock, so with its scale squared.
    struct ObstacleDefinition {
        std::string id;
        float radius = 40.f;                 // "radius": px at scale 1
        int corners = 9;                     // "corners": of its outline
        float roughness = 0.35f;             // "roughness": 0 round to 1 very jagged
        sf::Color color{112, 104, 96};       // "color"
        float health = 0.f;                  // "health" at scale 1; 0: it can't be destroyed
        int scrap = 0;                       // "scrap" it drops when destroyed, at scale 1
        // "split": { "into", "count", "scale", "min_scale" }: when destroyed it breaks into
        // `count` of `into`, each `scale` times its own size, unless they'd be smaller than
        // min_scale
        std::string splitInto;
        int splitCount = 0;
        float splitScale = 0.6f;
        float splitMinScale = 0.5f;
        float glow = 0.f;                    // "glow" (0-4)
        std::shared_ptr<const ActionTable> effects; // "effects": replaces actions.json per action
    };

    // assets/structures/*.json: something the sector layer places, laid out by a Lua
    // function (CUSTOM_ENTITIES.md, Structures). Each sector picks one of those that fit
    // the distance of its structure's centre, by weight; one without "plan" leaves the
    // sector empty.
    struct StructureDefinition {
        std::string id;
        float weight = 1.f;   // "weight"
        int minDistance = 0;  // "min_distance": chunks from where the run starts
        int maxDistance = -1; // "max_distance": -1 for no limit
        std::string script;   // "script"
        std::string plan;     // "plan": the Lua function that lays it out

        [[nodiscard]] bool fits(const int distance) const {
            return weight > 0.f && distance >= minDistance && (maxDistance < 0 || distance <= maxDistance);
        }
    };
}

#endif //METEORSHIP_DEFINITIONS_H
