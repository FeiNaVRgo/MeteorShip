#ifndef METEORSHIP_PILOTS_H
#define METEORSHIP_PILOTS_H

// Pilots: who flies the ship in a run, defined in Lua with pilots.define (CUSTOM_ENTITIES.md,
// Pilots; the registry is in PilotRegistry.h). A pilot picks the ship, changes its stats,
// may fly it with a controller of its own, brings abilities on keys and hooks that react
// to the run, and the kit it starts with. C++ supplies the parts (pilots::PilotStats,
// ship::Abilities and AbilitySystem, ship::PilotHooks) and puts them together
// here; the pilots themselves stay in Lua.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Input/Bindings.h"
#include "game/Pilots/PilotStats.h"

namespace ms::engine {
    class World;
}
namespace ms::content {
    struct ShipDefinition;
}

namespace ms::pilots {
    // the ship a pilot flies when it names none: assets/ships/player_ship.json
    inline constexpr std::string_view DefaultShip = "player_ship";

    struct PilotAbilityInfo {
        std::string name;
        // the key or mouse button its pilot names ("key"); nullopt: the player's control for
        // its place in the list (`action`, ship/Controls.h: ability_1 ... ability_4)
        std::optional<engine::input::Input> key;
        // empty when it has a key of its own, or no control is left for its place (or its
        // "key" names none): then nothing uses it
        std::string action;
        float cooldown = 0.f;
        float duration = 0.f;

        [[nodiscard]] bool usable() const { return key || !action.empty(); }
    };

    // a pilot's stats that change the ship when it is made (the rest are PilotStats)
    struct PilotShipStats {
        float hull = 1.f;        // its health
        float speed = 1.f;       // its thrust (both ways) and top speed
        float handling = 1.f;    // how fast it turns
        float pickupRange = 1.f; // how far it picks things up, pulls them in and reaches with E
    };

    // A pilot as the menus and the run need it, read from its pilots.define table.
    struct PilotInfo {
        std::string id;
        std::string name;        // "name"; the id without one
        std::string description; // "description"
        std::string ship{DefaultShip}; // "ship": assets/ships/<ship>.json
        std::string portrait;    // "portrait": a sprite; empty for the ship's
        std::string locked;      // "locked": how it is unlocked; empty when it is open from the start
        PilotShipStats shipStats;
        PilotStats stats;
        std::vector<PilotAbilityInfo> abilities;
        // "loadout": turret and spell ids it starts with; nullopt without a loadout, for
        // the items the definition files mark "starting"
        std::optional<std::vector<std::string>> turrets;
        std::optional<std::vector<std::string>> spells;
    };

    // The table pilots.define registered under that id, if any.
    [[nodiscard]] sol::optional<sol::table> pilotTable(sol::state_view lua, std::string_view id);

    // The pilot with that id; nullopt when there is none. Abilities on a key name that
    // doesn't exist are logged once and kept without a key.
    [[nodiscard]] std::optional<PilotInfo> readPilot(sol::state_view lua, std::string_view id);

    // Every pilot, in the order they were first defined.
    [[nodiscard]] std::vector<PilotInfo> listPilots(sol::state_view lua);

    // The ship as this pilot flies it: health, thrust, top speed, turning and pickup reach.
    void applyPilotStats(content::ShipDefinition& ship, const PilotShipStats& stats);

    // Puts the pilot onto a ship made with applyPilotStats: PilotStats, its abilities
    // (Abilities), its on_kill / on_wave_started (PilotHooks), its on_damage (after the
    // ship's own) and its controller (in place of the ship's); then runs its on_start
    // when runStarts (a new run, not a saved one carried on). Nothing happens when there
    // is no pilot with that id.
    void attachPilot(engine::World& world, sol::state_view lua, engine::ecs::Entity ship, std::string_view id,
                     bool runStarts = true);
}

#endif //METEORSHIP_PILOTS_H
