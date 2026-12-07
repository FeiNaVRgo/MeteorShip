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
    // Loot tiers go from 0 (the first waves, near the start) to this; see LootTables.
    inline constexpr int MaxLootTier = 6;

    // "spawn": { "tiers": [0, 1, 2], "weights": [1, 1, 0.5] } on a spell or turret: the loot
    // tiers it turns up at when a table picks "any" spell or turret (and in the shop), and
    // how often against the others there (Noita's spawn levels). Without "spawn": every
    // tier, weight 1. "spawn": false: never picked that way (a table can still name it).
    struct SpawnTiers {
        std::vector<int> tiers;     // empty: every tier
        std::vector<float> weights; // one per tier; empty: 1 for each
        bool never = false;

        // how often at that tier; 0 when it doesn't turn up there
        [[nodiscard]] float weightAt(const int tier) const {
            if (never) return 0.f;
            if (tiers.empty()) return 1.f;
            for (std::size_t i = 0; i < tiers.size(); ++i) {
                if (tiers[i] == tier) return i < weights.size() ? weights[i] : 1.f;
            }
            return 0.f;
        }
    };

    struct SpellDefinition {
        std::string id;
        std::string type = "projectile"; // "type": projectile, modifier, multicast...; loot tables can ask for one
        inventory::Spell spell;
        bool enemyOnly = false;        // "enemy_only": kept out of the player's inventory
        bool starting = false;         // "starting": in the inventory when a run starts
        static constexpr int DefaultPrice = 25;
        int price = DefaultPrice;      // "price": scrap in the shop; -1 keeps it out of the shop
        SpawnTiers spawn;              // "spawn"
        // "locked": how a save file unlocks it (shown in the collection); empty: open from
        // the start. Until unlocked it never drops and isn't sold.
        std::string locked;
    };

    struct TurretDefinition {
        std::string id;
        inventory::Turret turret;
        std::vector<std::string> spells; // "spells": spell ids, one per slot
        bool enemyOnly = false;        // "enemy_only": never mounted on the player
        bool starting = false;         // "starting": mounted when a run starts
        static constexpr int DefaultPrice = 80;
        int price = DefaultPrice;      // "price": scrap in the shop; -1 keeps it out of the shop
        SpawnTiers spawn;              // "spawn"
        std::string locked;            // "locked", as for spells
    };

    // One line of a loot table: what it gives when it is picked, and how often against the
    // table's other lines ("weight").
    struct LootEntry {
        enum class Kind {
            Spell,     // "spell": that spell
            Turret,    // "turret": that turret
            Item,      // a spell or a turret by id (an enemy's old "loot" list)
            AnySpell,  // "any": "spell", optionally of one "type": by the spells' spawn tiers
            AnyTurret, // "any": "turret": by the turrets' spawn tiers
            Scrap,     // "scrap": [least, most] (or one number)
            Nothing,   // "nothing": true
            Table,     // "table": what another table gives
        };
        Kind kind = Kind::Nothing;
        std::string id;        // Spell, Turret, Item, Table; AnySpell: the spell "type" ("" for any)
        int scrapLeast = 0;
        int scrapMost = 0;
        float weight = 1.f;
    };

    // Where a table's tier comes from ("tier" in its file).
    enum class LootTier {
        Source,   // "source" (default): what dropped it decides (a wave enemy the wave, a chunk's
                  // things how far they are from the start)
        Wave,     // "wave": how many waves in
        Distance, // "distance": how far from the start
        Highest,  // "highest": the higher of the two
        Fixed,    // a number
    };

    // assets/loot/*.json: what something drops (CUSTOM_ENTITIES.md, Loot tables)
    struct LootTableDefinition {
        std::string id;
        float chance = 1.f;    // "chance": that it drops anything at all
        int rolls = 1;         // "rolls": lines picked when it does
        LootTier tier = LootTier::Source;
        int fixedTier = 0;     // "tier": a number
        int tierOffset = 0;    // "tier_offset": added to the tier (a boss drops better)
        std::vector<LootEntry> entries;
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
        // "loot": a loot table's id, or a list of spell and turret ids (one picked per drop,
        // Catalog makes it the table "enemy:<id>"); empty: drops no items
        std::string lootTable;
        std::vector<std::string> loot;
        // "drop_chance", 0..1: that it drops anything; with a table, in place of the table's chance
        std::optional<float> dropChance;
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

    // assets/ships/<id>.json: a ship a pilot can fly ("ship" in pilots.define;
    // player_ship when it names none)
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
        std::optional<sf::Color> color;         // "color": a tint over its sprite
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
