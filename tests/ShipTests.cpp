// Loading the player ship: its Lua controller, and that a broken Lua part leaves a
// ship that still flies. Fixtures are in tests/data/ships and tests/lua/ship.lua.

#include <string>

#include "TestFramework.h"
#include "game/Content/DefinitionLoader.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/DataPath.h"

using namespace ms;

namespace {
    // a ship fixture, loaded the way SceneMain does (one turret mount)
    content::ShipDefinition loadShip(engine::scripting::ScriptManager& scripts, const std::string& name) {
        engine::utility::initDataRoot();
        const engine::utility::AssetManager assets; // ships name their sprite; nothing is looked up
        return content::DefinitionLoader{scripts, assets}.loadShip(
            engine::utility::dataPath("tests/data/ships/" + name + ".json"), 1);
    }
}

TEST(ship_without_controller_flies_with_the_keyboard) {
    engine::scripting::ScriptManager scripts;
    const auto ship = loadShip(scripts, "plain");
    CHECK(!ship.handling.controller);
    CHECK(ship.handling.thrust == 100.f);
}

TEST(ship_controller_comes_from_its_script) {
    engine::scripting::ScriptManager scripts;
    CHECK(static_cast<bool>(loadShip(scripts, "controlled").handling.controller));
}

TEST(broken_ship_lua_is_left_out_instead_of_failing_the_ship) {
    engine::scripting::ScriptManager scripts;
    // each still loads, without the broken part: the built-in handling flies it
    CHECK(!loadShip(scripts, "missing_function").handling.controller);
    CHECK(!loadShip(scripts, "missing_script").handling.controller);
    // a broken "lua" effect costs the effects, not the controller
    const auto ship = loadShip(scripts, "broken_effect");
    CHECK(!ship.effects);
    CHECK(static_cast<bool>(ship.handling.controller));
}

TEST(ship_resistances_scale_damage_by_type) {
    engine::scripting::ScriptManager scripts;
    const auto ship = loadShip(scripts, "resistant");
    CHECK(ship.resistances.has_value());
    CHECK(ship.resistances->factorFor(components::DamageType::Fire) == 0.5f);
    CHECK(ship.resistances->factorFor(components::DamageType::Explosion) == 0.f);
    CHECK(ship.resistances->factorFor(components::DamageType::Frost) == 1.f); // not listed: full damage
    CHECK(!loadShip(scripts, "plain").resistances);
    // a damage type that doesn't exist is a mistake in the file
    CHECK_THROWS(loadShip(scripts, "bad_resistance"));
}

TEST(ship_on_damage_and_pickup_settings_load) {
    engine::scripting::ScriptManager scripts;
    const auto ship = loadShip(scripts, "shielded");
    CHECK(static_cast<bool>(ship.onDamage));
    CHECK(ship.pickups.pickupRadius == 50.f);
    CHECK(ship.pickups.magnetRadius == 300.f);
    CHECK(ship.pickups.magnetSpeed == components::PickupTuning{}.magnetSpeed); // not given: the default
    const auto plain = loadShip(scripts, "plain");
    CHECK(!plain.onDamage);
    CHECK(plain.pickups.pickupRadius == components::PickupTuning{}.pickupRadius);
}
