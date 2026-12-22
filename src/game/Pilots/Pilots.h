#ifndef METEORSHIP_PILOTS_H
#define METEORSHIP_PILOTS_H

// Pilots: who flies the ship in a run, defined in Lua with pilots.define (CUSTOM_ENTITIES.md,
// Pilots; the registry is in PilotRegistry.h). A pilot picks the ship, changes its stats,
// may fly it with a controller of its own, brings abilities on keys and hooks that react
// to the run, and the kit it starts with. What it does for the ship is a trait
// (Ship/Traits.h), as an item's is; it is read and put on the ship here. The pilots
// themselves stay in Lua.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/ECS.h"
#include "engine/ECS/Entity.h"
#include "engine/Input/Bindings.h"
#include "game/Inventory/ItemKind.h"
#include "game/Ship/ShipStats.h"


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

    // A pilot as the menus and the run need it, read from its pilots.define table.
    struct PilotInfo {
        std::string id;
        std::string name;        // "name"; the id without one
        std::string description; // "description"
        std::string ship{DefaultShip}; // "ship": assets/ships/<ship>.json
        std::string portrait;    // "portrait": a sprite; empty for the ship's
        std::string locked;      // "locked": how it is unlocked; empty when it is open from the start
        ship::ShipStats stats;
        std::vector<PilotAbilityInfo> abilities;
        // "loadout": the ids of the items it starts with, by kind; nullopt without a loadout,
        // for those the definition files mark "starting"
        std::optional<inventory::Kit> loadout;
    };

    // The table pilots.define registered under that id, if any.
    [[nodiscard]] sol::optional<sol::table> pilotTable(sol::state_view lua, std::string_view id);

    // The pilot with that id; nullopt when there is none. Abilities on a key name that
    // doesn't exist are logged once and kept without a key.
    [[nodiscard]] std::optional<PilotInfo> readPilot(sol::state_view lua, std::string_view id);

    // Every pilot, in the order they were first defined.
    [[nodiscard]] std::vector<PilotInfo> listPilots(sol::state_view lua);

    // Puts the pilot onto a ship just made: its stats (the run-long ones as PilotStats, which
    // scripts may change), its abilities and hooks as the ship's first trait, and its controller
    // in place of the ship's. Its on_start is the trait's onGain, left to whoever starts the run.
    // Nothing happens when there is no pilot with that id.
    void attachPilot(engine::ecs::ECS& ecs, sol::state_view lua, engine::ecs::Entity ship, std::string_view id);
}

#endif //METEORSHIP_PILOTS_H
