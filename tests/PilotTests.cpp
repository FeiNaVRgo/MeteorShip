// Pilots: what pilots.define accepts, reading a pilot back (defaults, keys, kit), the
// stats a pilot puts on its ship, an ability's readiness, and the shipped pilots with
// the ships they fly.

#include "TestFramework.h"

#include <set>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"
#include "game/Ship/Abilities.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Inventory/Inventory.h"
#include "game/Pilots/PilotRegistry.h"
#include "game/Pilots/Pilots.h"

using namespace ms;
using inventory::ItemKind;

namespace {
    // a bare Lua state with the registry
    sol::state pilotState() {
        sol::state lua;
        lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string, sol::lib::math);
        pilots::installPilotRegistry(lua);
        return lua;
    }

    bool defines(sol::state& lua, const std::string& code) {
        return lua.safe_script(code, sol::script_pass_on_error).valid();
    }
}

TEST(pilots_define_refuses_what_it_cant_use) {
    auto lua = pilotState();
    CHECK(defines(lua, "pilots.define('fine', { stats = { speed = 1.2, scrap_gain = 0 } })"));
    CHECK(!defines(lua, "pilots.define('', {})"));
    CHECK(!defines(lua, "pilots.define('typo', { stats = { sped = 1.2 } })"));
    CHECK(!defines(lua, "pilots.define('negative', { stats = { hull = -1 } })"));
    CHECK(!defines(lua, "pilots.define('no_use', { abilities = { { name = 'Dash' } } })"));
    CHECK(!defines(lua, "pilots.define('no_name', { abilities = { { use = function() end } } })"));
    CHECK(!defines(lua, "pilots.define('bad_key', { abilities = { { name = 'D', key = true, use = function() end } } })"));
    CHECK(!defines(lua, "pilots.define('bad_kit', { loadout = { turrets = 'repeater' } })"));
    CHECK(!defines(lua, "pilots.define('bad_hook', { on_kill = 5 })"));
    // only the one that was fine is there
    CHECK(pilots::listPilots(lua).size() == 1);
}

TEST(pilots_read_back_with_defaults_in_the_order_defined) {
    auto lua = pilotState();
    CHECK(defines(lua, R"lua(
        pilots.define("zed", {})
        pilots.define("amy", {
            name = "Amy", ship = "interceptor", locked = "Reach wave 8",
            stats = { hull = 0.5, fire_rate = 2 },
            loadout = { turrets = { "repeater" } },
            abilities = {
                { name = "Dash", use = function() end },
                { name = "Shield", key = "Q", cooldown = 3, duration = 1, use = function() end },
                { name = "Typo", key = "NoSuchKey", use = function() end },
            },
        })
        pilots.define("zed", { name = "Zed" }) -- defined again: keeps its place
    )lua"));

    const auto pilots = pilots::listPilots(lua);
    CHECK(pilots.size() == 2);
    CHECK(pilots[0].id == "zed" && pilots[1].id == "amy");

    const auto& zed = pilots[0];
    CHECK(zed.name == "Zed");
    CHECK(zed.ship == pilots::DefaultShip);
    CHECK(zed.locked.empty());
    CHECK(zed.shipStats.hull == 1.f && zed.stats.damage == 1.f);
    CHECK(zed.abilities.empty());
    CHECK(!zed.loadout); // no loadout: the "starting" items

    const auto& amy = pilots[1];
    CHECK(amy.name == "Amy" && amy.ship == "interceptor" && amy.locked == "Reach wave 8");
    CHECK(amy.shipStats.hull == 0.5f && amy.shipStats.speed == 1.f);
    CHECK(amy.stats.fireRate == 2.f);
    CHECK(amy.abilities.size() == 3);
    // the player's control for its place
    CHECK(!amy.abilities[0].key && amy.abilities[0].action == "ability_1" && amy.abilities[0].usable());
    CHECK(amy.abilities[1].key == engine::input::Input{sf::Keyboard::Key::Q} && amy.abilities[1].action.empty());
    CHECK(amy.abilities[1].cooldown == 3.f && amy.abilities[1].duration == 1.f);
    CHECK(!amy.abilities[2].usable()); // logged; it can't be used
    // a loadout lists the whole kit: no spells means none
    CHECK(amy.loadout && (*amy.loadout)[ItemKind::Turret] == std::vector<std::string>{"repeater"});
    CHECK(amy.loadout && (*amy.loadout)[ItemKind::Spell].empty());

    CHECK(!pilots::readPilot(lua, "nobody"));
}

TEST(pilot_stats_change_the_ship) {
    content::ShipDefinition ship;
    ship.health = 100.f;
    ship.handling.thrust = 300.f;
    ship.handling.reverseThrust = 100.f;
    ship.handling.maxSpeed = 200.f;
    ship.handling.turnRate = 180.f;
    ship.pickups.magnetRadius = 50.f;
    pilots::applyPilotStats(ship, {.hull = 1.5f, .speed = 0.5f, .handling = 2.f, .pickupRange = 2.f});
    CHECK(ship.health == 150.f);
    CHECK(ship.handling.thrust == 150.f && ship.handling.reverseThrust == 50.f && ship.handling.maxSpeed == 100.f);
    CHECK(ship.handling.turnRate == 360.f);
    CHECK(ship.pickups.magnetRadius == 100.f);
    // never so little hull that the ship is lost before it starts
    pilots::applyPilotStats(ship, {.hull = 0.f});
    CHECK(ship.health == 1.f);
}

TEST(ability_readiness_follows_its_cooldown) {
    ship::Ability ability{.name = "Dash", .cooldown = 4.f};
    CHECK(ability.ready() && ability.readiness() == 1.f);
    ability.remaining = 1.f;
    CHECK(!ability.ready() && ability.readiness() == 0.75f);
    ship::Abilities abilities{.list = {ability}};
    CHECK(abilities.find("Dash") != nullptr && abilities.find("Blink") == nullptr);
}

TEST(shipped_pilots_load_with_their_ships) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    pilots::installPilotRegistry(scripts.state());
    engine::assets::AssetManager assets; // ships name their sprite; nothing is looked up
    const content::DefinitionLoader loader{scripts, assets};
    const auto ids = loader.loadPilots();
    const std::set<std::string> defined(ids.begin(), ids.end());
    for (const char* id : {"rook", "vex", "bastion"}) CHECK(defined.contains(id));
    CHECK(ids.front() == "rook"); // the select screen's first card

    for (const auto& pilot : pilots::listPilots(scripts.state())) {
        // the ship it flies loads, with a mount for every turret in its kit
        const auto ship = loader.loadShip(engine::files::dataPath("assets/ships/" + pilot.ship + ".json"),
                                          inventory::Inventory{}.slotCount(ItemKind::Turret));
        CHECK(ship.turretMounts.size() >= pilot.loadout.value_or(inventory::Kit{})[ItemKind::Turret].size());
        for (const auto& ability : pilot.abilities) CHECK(ability.usable());
    }
}
