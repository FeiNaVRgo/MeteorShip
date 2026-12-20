#ifndef METEORSHIP_DEFINITIONS_H
#define METEORSHIP_DEFINITIONS_H

// What the game's JSON files describe, after loading (see DefinitionLoader and
// CUSTOM_ENTITIES.md). Fields are read by their names in snake_case (json::readFields), as the
// marks on them say (engine/Files/JsonMarks.h); the MS_JSON_HIDDEN ones are read by the loader
// itself, and note their key.

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "game/Combat/Damage.h"
#include "game/Enemies/Enemy.h"
#include "game/Combat/HealthBar.h"
#include "engine/Files/JsonMarks.h"
#include "engine/Graphics/Light.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Player.h"
#include "game/Content/ActionTable.h"
#include "game/Inventory/ItemKind.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

namespace ms::content {
    // the largest score, scrap or price a file may give, so sums can't overflow
    inline constexpr int MaxAmount = 1'000'000;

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

    // What the file of any item says about getting it, whatever kind it is.
    struct ItemDefinition {
        MS_JSON_REQUIRED std::string id;
        bool enemyOnly = false; // the player never has it
        bool starting = false;  // carried or mounted when a run starts
        int price = 0;          // scrap in the shop; -1 keeps it out of the shop
        SpawnTiers spawn;
        // how a save file unlocks it (shown in the collection); empty: open from the start.
        // Until unlocked it never drops and isn't sold.
        std::string locked;
    };

    struct SpellDefinition : ItemDefinition {
        static constexpr int DefaultPrice = 25; // without a "price"
        std::string type = "projectile"; // "type": projectile, modifier, multicast...; loot tables can ask for one
        inventory::Spell spell;
    };

    struct TurretDefinition : ItemDefinition {
        static constexpr int DefaultPrice = 80;
        inventory::Turret turret;
        std::vector<std::string> spells; // "spells": spell ids, one per slot
    };

    // One line of a loot table: what it gives when it is picked, and how often against the
    // table's other lines ("weight").
    struct LootEntry {
        enum class Kind {
            Item,    // "spell" or "turret": that one (`item` and `id`)
            ItemId,  // an item by its id alone, whichever kind has it (an enemy's old "loot" list)
            Any,     // "any": "spell" (optionally of one "type") or "turret": by their spawn tiers
            Scrap,   // "scrap": [least, most] (or one number)
            Nothing, // "nothing": true
            Table,   // "table": what another table gives
        };
        Kind kind = Kind::Nothing;
        inventory::ItemKind item = inventory::ItemKind::Spell; // Item, Any
        std::string id;        // Item, ItemId, Table
        std::string type;      // Any: the spells' "type"; empty for any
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
        MS_JSON_REQUIRED std::string id;
        MS_JSON_CLAMPED(0, 1) float chance = 1.f; // that it drops anything at all
        MS_JSON_CLAMPED(0, 32) int rolls = 1;     // lines picked when it does
        MS_JSON_HIDDEN LootTier tier = LootTier::Source; // "tier": one of those, or a number
        MS_JSON_HIDDEN int fixedTier = 0;                // the number
        MS_JSON_CLAMPED(-MaxLootTier, MaxLootTier) int tierOffset = 0; // added to the tier (a boss drops better)
        MS_JSON_HIDDEN std::vector<LootEntry> entries;   // "entries"
    };

    // What every craft is, the player's ships and the enemies alike: how it looks, its hull and
    // its outline.
    struct CraftDefinition {
        std::string sprite;
        MS_JSON_NOT_NEGATIVE float drag = 0.f;    // per second
        MS_JSON_ABOVE_ZERO float health = 30.f;
        // "shape", "collision_shape" and "hitboxes" (see ShapeJson.h); empty = the sprite's rectangle
        MS_JSON_HIDDEN std::vector<sf::Vector2f> collisionShape;
        MS_JSON_HIDDEN std::vector<sf::FloatRect> hitboxes;
        std::optional<engine::graphics::Light> light; // a light it carries
        MS_JSON_HIDDEN std::shared_ptr<const ActionTable> effects; // "effects": replaces actions.json per action
        MS_JSON_CLAMPED(0, 4) float glow = 0.f;       // how much it glows and blooms
        std::optional<sf::Color> color;               // a tint over its sprite
        std::optional<combat::Resistances> resistances; // damage multipliers by type
        // "behavior": on_damage, a Lua function from its "script" (shields, a second life...),
        // attached as a combat::OnDamage
        MS_JSON_HIDDEN std::function<void(combat::DamageContext&)> onDamage;
    };

    // assets/entities/enemies/*.json
    struct EnemyDefinition : CraftDefinition {
        MS_JSON_REQUIRED std::string id;
        MS_JSON_REQUIRED std::string name;
        MS_JSON_REQUIRED std::string behaviorTree; // an XML file
        boost::json::object parameters;            // handed to the tree's Lua nodes
        MS_JSON_NOT_NEGATIVE float maxAcceleration = 0.f; // px/s per second
        float contactDamage = 10.f;
        MS_JSON_NOT_NEGATIVE MS_JSON_CLAMPED(0, MaxAmount) int score = 10;
        std::vector<std::string> turrets;          // turret ids the enemy fires
        MS_JSON_NOT_NEGATIVE float fireRange = 320.f; // px; how close auto fire waits for
        bool autoFire = true;                      // false leaves firing to the behavior tree / Lua
        MS_JSON_ABOVE_ZERO float farDistance = 5.f;   // screens: left behind past this
        MS_JSON_HIDDEN bool removeWhenFar = false; // "when_far": "return" (default) or "remove"
        // "loot": a loot table's id, or a list of spell and turret ids (one picked per drop,
        // Catalog makes it the table "enemy:<id>"); empty: drops no items
        MS_JSON_HIDDEN std::string lootTable;
        MS_JSON_HIDDEN std::vector<std::string> loot;
        // that it drops anything; with a table, in place of the table's chance
        MS_JSON_CLAMPED(0, 1) std::optional<float> dropChance;
        MS_JSON_NOT_NEGATIVE MS_JSON_CLAMPED(0, MaxAmount) int scrap = 5; // dropped on every kill, spent in the shop
        MS_JSON_ABOVE_ZERO float scale = 1.f;      // its size (sprite, outline, hitboxes)
        // "behavior": on_spawn / on_death / on_contact, Lua functions from its "script"
        MS_JSON_HIDDEN std::shared_ptr<const enemies::EnemyHooks> hooks;
        std::optional<combat::HealthBar> healthBar; // an object, or false for none; nullopt: the default bar
    };

    // assets/ships/<id>.json: a ship a pilot can fly ("ship" in pilots.define;
    // player_ship when it names none)
    struct ShipDefinition : CraftDefinition {
        ShipDefinition() : CraftDefinition{.sprite = "JetFighter-Var3-Spritesheet", .drag = 1.2f, .health = 100.f} {}

        std::string name; // what the pilots' cards call it; empty: its id
        // written beside the rest: "thrust", "reverse_thrust", "turn_rate", "max_speed", and
        // "controller", a Lua function from "script" that flies the ship instead of W/A/S/D
        MS_JSON_HIDDEN ship::Player handling;
        MS_JSON_NOT_NEGATIVE float invulnerabilityTime = 0.75f;  // seconds, after a hit
        MS_JSON_HIDDEN std::vector<sf::Vector2f> turretMounts;   // "turret_mounts": [{ "x", "y" }], from the sprite's top-left
        inventory::PickupTuning pickups;
    };

    // What the world places by how far out it is: each time, one of those that fit the distance
    // is picked, by weight.
    struct PickedByDistance {
        MS_JSON_REQUIRED std::string id;
        MS_JSON_NOT_NEGATIVE float weight = 1.f;  // how often, against the others that fit
        MS_JSON_NOT_NEGATIVE int minDistance = 0; // at least this many chunks from where the run starts
        int maxDistance = -1;                     // at most this many; -1 for no limit
        std::string script;                       // where its function is

        [[nodiscard]] bool fits(const int distance) const {
            return weight > 0.f && distance >= minDistance && (maxDistance < 0 || distance <= maxDistance);
        }
    };

    // assets/chunks/*.json: one kind of chunk the world can generate (CUSTOM_ENTITIES.md,
    // Chunk generators). Each chunk picks one.
    struct ChunkGeneratorDefinition : PickedByDistance {
        std::string generate; // the Lua function that fills the chunk; none leaves it empty
    };

    // assets/structures/*.json: something the sector layer places, laid out by a Lua
    // function (CUSTOM_ENTITIES.md, Structures). Each sector picks one by the distance of its
    // structure's centre; one without "plan" leaves the sector empty.
    struct StructureDefinition : PickedByDistance {
        std::string plan; // the Lua function that lays it out
    };
}

#endif //METEORSHIP_DEFINITIONS_H
