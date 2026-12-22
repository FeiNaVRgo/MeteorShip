// Traits (game/Ship/Traits.h): what a pilot and items do for the ship. That their stats count
// exactly once however often they are worked out, saved and loaded; whose ability is on which
// control; which hooks run, in what order, and what a script finds in them; and how an item's
// file says it (game/Content/TraitDefinition.h).

#include "TestFramework.h"

#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <boost/json.hpp>
#include <sol/sol.hpp>

#include "BareWorld.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Scripting/LuaBind.h"
#include "engine/Scripting/ScriptManager.h"
#include "game/Combat/Damage.h"
#include "game/Combat/DealDamage.h"
#include "game/Combat/Health.h"
#include "game/Content/LoadContext.h"
#include "game/Content/TraitDefinition.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Pickup.h"
#include "game/Items/ItemTraits.h"
#include "game/Pilots/PilotRegistry.h"
#include "game/Pilots/PilotStats.h"
#include "game/Pilots/Pilots.h"
#include "game/Pilots/lua_pilot_bindings.h"
#include "game/Run/RunEvents.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Player.h"
#include "game/Ship/TraitState.h"
#include "game/Ship/TraitSystem.h"
#include "game/Ship/Traits.h"

using namespace ms;
using ship::NamedTrait;
using ship::Trait;
using test::BareWorld;

namespace {
    NamedTrait with(std::string id, Trait trait) { return {std::move(id), std::make_shared<const Trait>(std::move(trait))}; }

    ship::Ability ability(std::string name, const float duration = 0.f) {
        return {.name = std::move(name), .cooldown = 10.f, .duration = duration, .use = [](ship::AbilityContext&) { return true; }};
    }

    constexpr const char* TestPilot = R"lua(
        pilots.define("tess", {
            stats = { hull = 0.75, speed = 1.2, handling = 1.25, damage = 1.15, fire_rate = 1.1, pickup_range = 1.3 },
            abilities = { { name = "Dash", cooldown = 4, duration = 1, use = function() end } },
        })
    )lua";

    boost::json::value json(const char* text) { return boost::json::parse(text); }
}

TEST(stats_multiply_and_the_good_in_them_grows_with_strength) {
    ship::ShipStats stats{.hull = 1.2f, .damage = 0.8f};
    CHECK(stats.at(1.f) == stats);
    CHECK(stats.at(0.f) == ship::ShipStats{});
    const auto stronger = stats.at(1.5f);
    CHECK(std::abs(stronger.hull - 1.3f) < 1e-5f && stronger.damage == 0.8f && stronger.speed == 1.f); // what is worse stays
    const auto weaker = stats.at(0.5f);
    CHECK(std::abs(weaker.hull - 1.1f) < 1e-5f && std::abs(weaker.damage - 0.9f) < 1e-5f);

    ship::ShipStats both{.hull = 2.f, .scrapGain = 3.f};
    both *= {.hull = 1.5f, .speed = 4.f};
    CHECK((both == ship::ShipStats{.hull = 3.f, .speed = 4.f, .scrapGain = 3.f}));
    CHECK(ship::findShipStat("fire_rate") && !ship::findShipStat("fire rate"));
}

TEST(a_pilots_stats_change_the_ship) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    ship::setPilotTrait(bare.ecs, ship, with("pilot:a", {.stats = {.hull = 1.5f, .speed = 0.5f, .handling = 2.f, .pickupRange = 2.f}}));
    CHECK(bare.health(ship).max == 150.f && bare.health(ship).current == 150.f);
    const auto& player = bare.player(ship);
    CHECK(player.thrust == 150.f && player.reverseThrust == 50.f && player.maxSpeed == 100.f && player.turnRate == 360.f);
    CHECK(bare.ecs.getComponent<inventory::PickupReach>(ship).tuning.magnetRadius == 100.f);

    // never so little hull that the ship is lost before it starts
    const auto frail = bare.makeShip();
    ship::setPilotTrait(bare.ecs, frail, with("pilot:b", {.stats = {.hull = 0.f, .speed = 0.f}}));
    CHECK(bare.health(frail).max == 1.f && bare.player(frail).maxSpeed == 1.f);
}

TEST(what_items_change_goes_when_they_do) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    ship::setPilotTrait(bare.ecs, ship, with("pilot:a", {.stats = {.hull = 0.75f, .speed = 1.2f}}));
    const auto before = bare.traits(ship).given;
    const auto plating = with("relic:plating", {.stats = {.hull = 1.3f, .speed = 0.9f, .damage = 1.1f}});
    const auto engine = with("relic:engine", {.stats = {.speed = 1.37f, .fireRate = 1.2f}});

    // however often, and in whatever order, they are worked out, each counts once
    for (int round = 0; round < 50; ++round) {
        CHECK(ship::setItemTraits(bare.ecs, ship, {plating}).gained.size() == 1);
        CHECK(ship::setItemTraits(bare.ecs, ship, {plating, engine}).gained.size() == 1);
        CHECK(ship::setItemTraits(bare.ecs, ship, {plating, engine}).gained.empty());
        ship::applyTraits(bare.ecs, ship);
        CHECK(std::abs(bare.health(ship).max - 97.5f) < 1e-3f);
        CHECK(std::abs(bare.player(ship).maxSpeed - 200.f * 1.2f * 0.9f * 1.37f) < 1e-3f);
        (void)ship::setItemTraits(bare.ecs, ship, {});
        CHECK(bare.traits(ship).given == before);
        CHECK(bare.health(ship).max == 75.f && bare.health(ship).current == 75.f);
        CHECK(bare.player(ship).maxSpeed == before.maxSpeed && bare.player(ship).thrust == before.thrust);
    }
}

TEST(a_hull_that_changes_stays_as_damaged_as_it_was) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    bare.health(ship).current = 40.f;
    const auto plating = with("relic:plating", {.stats = {.hull = 1.5f}});
    (void)ship::setItemTraits(bare.ecs, ship, {plating});
    CHECK(bare.health(ship).max == 150.f && bare.health(ship).current == 60.f);
    (void)ship::setItemTraits(bare.ecs, ship, {});
    CHECK(bare.health(ship).max == 100.f && bare.health(ship).current == 40.f); // giving and taking it repairs nothing
}

TEST(what_a_script_changed_on_the_ship_stays_changed) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    bare.player(ship).maxSpeed *= 2.f;  // a boost running while something is picked up
    bare.health(ship).max += 100.f;     // for good
    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:engine", {.stats = {.hull = 1.5f, .speed = 1.25f}})});
    CHECK(bare.player(ship).maxSpeed == 500.f && bare.player(ship).thrust == 375.f);
    CHECK(bare.health(ship).max == 300.f);
    bare.player(ship).maxSpeed /= 2.f; // the boost ends
    (void)ship::setItemTraits(bare.ecs, ship, {});
    CHECK(bare.player(ship).maxSpeed == 200.f && bare.health(ship).max == 200.f);
}

TEST(run_long_stats_are_the_pilots_as_they_are_now_times_the_items) {
    sol::state lua; // (before the ship, which holds functions of its)
    BareWorld bare;
    lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string);
    pilots::installPilotRegistry(lua);
    CHECK(lua.safe_script(TestPilot, sol::script_pass_on_error).valid());
    const auto ship = bare.makeShip();
    pilots::attachPilot(bare.ecs, lua, ship, "tess");
    CHECK(ship::statsOf(bare.ecs, ship).damage == 1.15f && ship::statsOf(bare.ecs, ship).fireRate == 1.1f);
    CHECK(bare.health(ship).max == 75.f && bare.player(ship).maxSpeed == 200.f * 1.2f);

    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:barrel", {.stats = {.damage = 2.f, .manaRecharge = 1.5f}})});
    CHECK(ship::statsOf(bare.ecs, ship).damage == 2.3f && ship::statsOf(bare.ecs, ship).manaRecharge == 1.5f);
    // an ability doubling the pilot's own for a while
    bare.ecs.getComponent<pilots::PilotStats>(ship).fireRate *= 2.f;
    CHECK(ship::statsOf(bare.ecs, ship).fireRate == 2.2f);
    bare.ecs.getComponent<pilots::PilotStats>(ship).damage = -1.f;
    CHECK(ship::statsOf(bare.ecs, ship).damage == 0.f);

    // nothing for whatever isn't the ship
    CHECK(ship::statsOf(bare.ecs, bare.ecs.createEntity()) == ship::ShipStats{});
    CHECK(ship::statsOf(bare.ecs, engine::ecs::NullEntity) == ship::ShipStats{});
}

TEST(a_traits_strength_is_how_much_of_it_counts) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    auto engine = with("relic:engine", {.stats = {.speed = 1.5f, .damage = 1.5f}, .abilities = {ability("Boost", 2.f)}});
    (void)ship::setItemTraits(bare.ecs, ship, {engine});
    CHECK(bare.player(ship).maxSpeed == 300.f && ship::durationOf(*bare.abilities(ship).find("Boost")) == 2.f);
    // stronger, with the same ability and the time it has left
    bare.abilities(ship).find("Boost")->remaining = 3.f;
    engine.strength = 2.f;
    CHECK(ship::setItemTraits(bare.ecs, ship, {engine, with("relic:other", {})}).gained.size() == 1);
    CHECK(bare.traits(ship).items[0]->strength == 2.f && bare.traits(ship).items[1]->strength == 1.f);
    CHECK(bare.player(ship).maxSpeed == 400.f && ship::statsOf(bare.ecs, ship).damage == 2.f);
    CHECK(ship::durationOf(*bare.abilities(ship).find("Boost")) == 4.f && bare.abilities(ship).find("Boost")->remaining == 3.f);
    // and back again
    engine.strength = 1.f;
    (void)ship::setItemTraits(bare.ecs, ship, {engine});
    CHECK(bare.player(ship).maxSpeed == 300.f && ship::statsOf(bare.ecs, ship).damage == 1.5f);
    CHECK(ship::durationOf(ability("nobody's", 2.f)) == 2.f);
}

TEST(two_of_one_item_are_two_traits) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    const auto plate = with("relic:plate", {.stats = {.hull = 2.f}});
    (void)ship::setItemTraits(bare.ecs, ship, {plate, plate});
    const auto& items = bare.traits(ship).items;
    CHECK(items.size() == 2 && items[0]->id == "relic:plate" && items[1]->id == "relic:plate#2");
    CHECK(bare.health(ship).max == 400.f);
}

TEST(items_abilities_take_the_controls_that_are_left) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    auto dash = ability("Dash");
    dash.action = "ability_1";
    ship::setPilotTrait(bare.ecs, ship, with("pilot:a", {.abilities = {dash}}));

    auto keyed = ability("Vent");
    keyed.key = engine::input::Input{sf::Keyboard::Key::F};
    const auto vent = with("relic:vent", {.abilities = {keyed}});
    const auto shield = with("relic:shield", {.abilities = {ability("Shield", 2.f), ability("Dash")}}); // the ship has a Dash
    const auto pulse = with("relic:pulse", {.abilities = {ability("Pulse"), ability("Echo"), ability("Too many")}});
    (void)ship::setItemTraits(bare.ecs, ship, {vent, shield});
    CHECK(bare.abilities(ship).list.size() == 3);
    CHECK(bare.abilities(ship).find("Dash")->action == "ability_1" && bare.abilities(ship).find("Dash")->owner->id == "pilot:a");
    CHECK(bare.abilities(ship).find("Vent")->action.empty() && bare.abilities(ship).find("Vent")->key);
    CHECK(bare.abilities(ship).find("Shield")->action == "ability_2");

    // one more item: the others keep their control and the time they have left
    bare.abilities(ship).find("Shield")->remaining = 7.f;
    bare.abilities(ship).find("Shield")->active = 1.5f;
    bare.abilities(ship).find("Dash")->remaining = 3.f;
    CHECK(ship::setItemTraits(bare.ecs, ship, {vent, shield, pulse}).ended.empty());
    CHECK(bare.abilities(ship).find("Shield")->remaining == 7.f && bare.abilities(ship).find("Dash")->remaining == 3.f);
    CHECK(bare.abilities(ship).find("Pulse")->action == "ability_3" && bare.abilities(ship).find("Echo")->action == "ability_4");
    CHECK(!bare.abilities(ship).find("Too many")); // logged; no control is left

    // gone while it runs: what is left to run is its end call, if it has one
    CHECK(ship::setItemTraits(bare.ecs, ship, {vent, pulse}).ended.empty());
    CHECK(!bare.abilities(ship).find("Shield") && bare.abilities(ship).find("Pulse")->action == "ability_3");
    CHECK(bare.abilities(ship).find("Too many")->action == "ability_2"); // now there is one
}

TEST(an_ability_that_goes_while_it_runs_still_ends) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    std::string ran;
    auto shield = ability("Shield", 2.f);
    shield.end = [&ran](ship::AbilityContext& context) { ran += context.name + " of " + context.trait->id + ";"; };
    const auto relic = with("relic:shield", {.abilities = {shield}, .onGain = [&ran](ship::TraitContext& context) {
                                                 ran += "gained " + context.trait->id + ";";
                                             }});
    ship::runChanges(bare.world, ship, ship::setItemTraits(bare.ecs, ship, {relic}));
    ship::runChanges(bare.world, ship, ship::setItemTraits(bare.ecs, ship, {relic})); // nothing new
    CHECK(ran == "gained relic:shield;");
    bare.abilities(ship).find("Shield")->active = 1.f;
    ship::runChanges(bare.world, ship, ship::setItemTraits(bare.ecs, ship, {}));
    CHECK(ran == "gained relic:shield;Shield of relic:shield;");
    CHECK(bare.abilities(ship).list.empty());
}

TEST(hooks_run_the_pilots_first_then_the_items) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    const auto victim = bare.ecs.createEntity();
    std::string ran;
    const auto says = [&ran](std::string what) {
        return [&ran, what = std::move(what)](ship::TraitContext& context) {
            ran += what + "/" + context.trait->id + "/" + std::to_string(context.wave) + (context.victim == engine::ecs::NullEntity ? "" : "/victim") + " ";
        };
    };
    const auto& opened = engine::eventType<run::ShopOpened>();
    ship::setPilotTrait(bare.ecs, ship, with("pilot:a", {.onKill = says("kill"), .onEvent = {{&opened, says("shop")}}}));
    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:b", {.onKill = says("kill"), .onWaveStarted = says("wave")}),
                                                 with("relic:c", {.stats = {.hull = 2.f}}), with("relic:d", {.onKill = says("kill")})});
    ship::runTraits(bare.world, ship, &Trait::onKill, victim);
    CHECK(ran == "kill/pilot:a/0/victim kill/relic:b/0/victim kill/relic:d/0/victim ");
    ran.clear();
    ship::runTraits(bare.world, ship, &Trait::onWaveStarted, engine::ecs::NullEntity, 7);
    CHECK(ran == "wave/relic:b/7 ");
    ran.clear();
    // an event only reaches those that listen for it
    const run::ShopOpened event{};
    ship::tellTraits(bare.world, ship, opened, &event);
    ship::tellTraits(bare.world, ship, engine::eventType<run::WaveStarted>(), &event);
    CHECK(ran == "shop/pilot:a/0 ");
    // no ship, no traits
    ship::runTraits(bare.world, engine::ecs::NullEntity, &Trait::onKill);
    ship::runTraits(bare.world, victim, &Trait::onKill);
    CHECK(ran == "shop/pilot:a/0 ");
}

TEST(each_on_damage_gets_what_the_one_before_left) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    std::string ran;
    const auto takes = [&ran](const float share) {
        return [&ran, share](combat::DamageContext& context) {
            ran += context.trait->id + " ";
            context.amount *= share;
        };
    };
    ship::setPilotTrait(bare.ecs, ship, with("pilot:a", {.onDamage = takes(0.5f)}));
    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:b", {.onDamage = takes(0.25f)}), with("relic:c", {.onDamage = takes(0.f)}),
                                                 with("relic:d", {.onDamage = takes(1.f)})});
    combat::DamageContext context{.world = bare.world, .entity = ship, .amount = 80.f};
    ship::runDamageTraits(bare.ecs, context);
    CHECK(context.amount == 0.f && context.trait == nullptr);
    CHECK(ran == "pilot:a relic:b relic:c "); // nothing left for the last
}

TEST(what_the_ship_deals_goes_through_its_traits_first) {
    BareWorld bare;
    const auto ship = bare.makeShip(), enemy = bare.makeShip();
    std::string ran;
    const auto notes = [&ran](const char* what, const float more) {
        return [&ran, what, more](combat::DamageContext& context) {
            ran += std::string(what) + " ";
            context.amount += more;
        };
    };
    ship::setPilotTrait(bare.ecs, ship, with("pilot:a", {.onDealDamage = notes("pilot", 1.f), .onDamage = notes("taken", 0.f)}));
    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:b", {.stats = {.damage = 2.f}, .onDealDamage = notes("relic", 2.f)})});
    bare.ecs.addComponent<combat::OnDamage>(enemy, combat::OnDamage{notes("armour", -3.f)});
    CHECK(combat::dealDamage(bare.world, enemy, {.amount = 10.f, .source = ship}));
    CHECK(ran == "pilot relic armour " && bare.health(enemy).current == 80.f);
    // what it takes from others isn't what it deals
    ran.clear();
    CHECK(combat::dealDamage(bare.world, ship, {.amount = 10.f, .source = enemy}) && ran == "taken ");
}

TEST(on_update_runs_every_step_until_the_ship_is_lost) {
    BareWorld bare;
    bare.world.registerSystem<ship::TraitSystem>();
    const auto ship = bare.makeShip();
    float passed = 0.f;
    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:a", {.onUpdate = [&](ship::TraitContext& context) { passed += context.deltaTime; }})});
    for (int step = 0; step < 4; ++step) bare.ecs.update(0.25f);
    CHECK(passed == 1.f);
    bare.health(ship).dead = true;
    bare.ecs.update(0.25f);
    CHECK(passed == 1.f);
}

TEST(a_ship_comes_back_from_a_save_as_it_was_however_often) {
    sol::state lua;
    BareWorld bare;
    lua.open_libraries(sol::lib::base, sol::lib::table, sol::lib::string);
    pilots::installPilotRegistry(lua);
    CHECK(lua.safe_script(TestPilot, sol::script_pass_on_error).valid());
    const std::vector items{with("relic:plating", {.stats = {.hull = 1.3f, .speed = 0.9f, .damage = 1.1f}}),
                            with("relic:shield", {.abilities = {ability("Shield", 2.f)}})};
    // as SceneMain and RunSaver make one: its pilot, its items, then what was saved
    const auto make = [&] {
        const auto ship = bare.makeShip();
        pilots::attachPilot(bare.ecs, lua, ship, "tess");
        (void)ship::setItemTraits(bare.ecs, ship, items);
        return ship;
    };
    auto ship = make();
    const auto max = bare.health(ship).max;
    const auto given = bare.traits(ship).given;
    bare.health(ship).current = 33.25f;
    bare.ecs.getComponent<pilots::PilotStats>(ship).fireRate = 2.2f; // an ability is running
    bare.abilities(ship).find("Dash")->remaining = 2.5f;
    bare.abilities(ship).find("Shield")->remaining = 8.75f;
    bare.abilities(ship).find("Shield")->active = 0.75f;

    for (int time = 0; time < 5; ++time) {
        const auto text = boost::json::serialize(engine::saves::saveComponents(bare.ecs, ship));
        bare.ecs.destroyEntity(ship);
        ship = make();
        engine::saves::loadComponents(bare.ecs, ship, json(text.c_str()).as_object());
        ship::applyTraits(bare.ecs, ship);

        CHECK(bare.health(ship).max == max && bare.health(ship).current == 33.25f);
        CHECK(bare.traits(ship).given == given && bare.player(ship).maxSpeed == given.maxSpeed);
        const auto stats = ship::statsOf(bare.ecs, ship);
        CHECK(stats.damage == 1.15f * 1.1f && stats.fireRate == 2.2f);
        CHECK(bare.abilities(ship).find("Dash")->remaining == 2.5f);
        CHECK(bare.abilities(ship).find("Shield")->remaining == 8.75f && bare.abilities(ship).find("Shield")->active == 0.75f);
        // and the same text again
        CHECK(boost::json::serialize(engine::saves::saveComponents(bare.ecs, ship)) == text);
    }
}

TEST(a_saved_hull_follows_what_the_files_say_now) {
    BareWorld bare;
    const auto saved = [&](const float itemHull, const float extra) {
        const auto ship = bare.makeShip();
        (void)ship::setItemTraits(bare.ecs, ship, {with("relic:plating", {.stats = {.hull = itemHull}})});
        bare.health(ship).max += extra;
        bare.health(ship).current = bare.health(ship).max / 2.f;
        return engine::saves::saveComponents(bare.ecs, ship);
    };
    const auto load = [&](const boost::json::object& from, const float itemHull) {
        const auto ship = bare.makeShip();
        (void)ship::setItemTraits(bare.ecs, ship, {with("relic:plating", {.stats = {.hull = itemHull}})});
        engine::saves::loadComponents(bare.ecs, ship, from);
        ship::applyTraits(bare.ecs, ship);
        return bare.health(ship);
    };
    // the item was made stronger since: half a hull is still half a hull
    CHECK(load(saved(1.5f, 0.f), 2.f).max == 200.f && load(saved(1.5f, 0.f), 2.f).current == 100.f);
    // what a script added stays, in proportion
    CHECK(load(saved(1.5f, 150.f), 2.f).max == 400.f);
    CHECK(load(saved(1.5f, 150.f), 1.5f).max == 300.f);
    // a run from before traits were saved keeps the hull it had
    auto old = saved(1.5f, 0.f);
    old.erase("Traits");
    CHECK(load(old, 1.5f).max == 150.f && load(old, 1.5f).current == 75.f);
}

TEST(a_boost_running_when_the_run_was_saved_ends_as_it_should) {
    BareWorld bare;
    const auto engine = [](const float speed) { return with("relic:engine", {.stats = {.speed = speed}}); };
    const auto ship = bare.makeShip();
    (void)ship::setItemTraits(bare.ecs, ship, {engine(1.5f)});
    bare.player(ship).maxSpeed *= 2.f; // an ability doubled it
    const auto saved = engine::saves::saveComponents(bare.ecs, ship);
    const auto load = [&](const float speed) {
        const auto made = bare.makeShip();
        (void)ship::setItemTraits(bare.ecs, made, {engine(speed)});
        engine::saves::loadComponents(bare.ecs, made, saved);
        ship::applyTraits(bare.ecs, made);
        return made;
    };
    const auto again = load(1.5f);
    CHECK(bare.player(again).maxSpeed == 600.f && bare.player(again).thrust == 450.f);
    bare.player(again).maxSpeed /= 2.f; // its end call
    (void)ship::setItemTraits(bare.ecs, again, {});
    CHECK(bare.player(again).maxSpeed == 200.f);
    // the item says something else since: what the script didn't touch is as it says now
    const auto tuned = load(2.f);
    CHECK(bare.player(tuned).maxSpeed == 800.f && bare.player(tuned).thrust == 600.f);
    // how far it reaches isn't saved, and isn't changed twice
    CHECK(bare.ecs.getComponent<inventory::PickupReach>(tuned).tuning.magnetRadius == 50.f);
}

TEST(a_script_finds_its_trait_and_keeps_its_state) {
    engine::scripting::ScriptManager scripts;
    BareWorld bare;
    engine::files::initDataRoot();
    engine::assets::AssetManager assets;
    auto& lua = scripts.state();
    pilots::lua_pilot_bind(lua);
    lua::bindDamageContext(lua);
    const content::LoadContext context{.scripts = scripts, .assets = assets};
    const auto file = json(R"({ "script": "tests/lua/traits.lua", "stats": { "speed": 1.5 },
        "behavior": { "on_kill": "count", "on_shop_opened": "hear", "on_damage": "soften" },
        "abilities": [{ "name": "Vent", "cooldown": 6, "duration": 1, "key": "F", "use": "vent", "on_end": "vent_end" }] })");
    context.loadScript(engine::files::json::Reader(file.as_object(), "coolant.json"));
    const auto trait = content::readTrait(engine::files::json::Reader(file.as_object(), "coolant.json"), context);
    CHECK(trait && trait->stats.speed == 1.5f && trait->abilities.size() == 1);
    if (!trait || trait->abilities.size() != 1) return;
    CHECK(trait->abilities[0].key && trait->abilities[0].cooldown == 6.f && trait->abilities[0].duration == 1.f);

    const auto wear = [&](const float strength) {
        const auto ship = bare.makeShip();
        (void)ship::setItemTraits(bare.ecs, ship, {{"relic:coolant", trait}, {"relic:other", trait, strength}});
        return ship;
    };
    const auto ship = wear(1.5f);
    const auto kill = [&](const engine::ecs::Entity whose) { ship::runTraits(bare.world, whose, &Trait::onKill, bare.ecs.createEntity()); };
    kill(ship);
    kill(ship);
    // each has a table of its own
    const sol::table seen = lua["pilots"]["seen"];
    CHECK(seen["last"].get<std::string>() == "relic:other 1.5 2");
    const run::ShopOpened event{.wave = 4};
    ship::tellTraits(bare.world, ship, engine::eventType<run::ShopOpened>(), &event);
    CHECK(seen["heard"].get<int>() == 2);
    combat::DamageContext damage{.world = bare.world, .entity = ship, .amount = 80.f};
    ship::runDamageTraits(bare.ecs, damage);
    CHECK(damage.amount == 20.f); // half of half

    // an ability finds it too
    auto& vent = *bare.abilities(ship).find("Vent");
    ship::AbilityContext use{.world = bare.world, .entity = ship, .name = "Vent", .trait = vent.owner.get()};
    CHECK(vent.use(use)); // returns nothing: used
    CHECK(!vent.use(use)); // returns false: it wasn't

    // the tables are in the save, and there again for the ship made from it
    const auto saved = json(boost::json::serialize(engine::saves::saveComponents(bare.ecs, ship)).c_str()).as_object();
    const auto again = wear(1.f);
    engine::saves::loadComponents(bare.ecs, again, saved);
    // (saved once more before a script asked for them)
    CHECK(engine::saves::saveComponents(bare.ecs, again).at("Traits") == saved.at("Traits"));
    kill(again);
    CHECK(seen["last"].get<std::string>() == "relic:other 1.0 3");
}

TEST(an_items_file_can_only_say_what_there_is) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    engine::assets::AssetManager assets;
    const content::LoadContext context{.scripts = scripts, .assets = assets};
    const auto read = [&](const char* text) {
        const auto file = json(text);
        const engine::files::json::Reader reader(file.as_object(), "test.json");
        context.loadScript(reader);
        return content::readTrait(reader, context);
    };
    CHECK(read(R"({ "name": "A stone" })") == nullptr); // does nothing
    CHECK(read(R"({ "stats": { "hull": 1.2, "pickup_range": 0 } })")->stats.pickupRange == 0.f);
    CHECK_THROWS(read(R"({ "stats": { "hul": 1.2 } })"));
    CHECK_THROWS(read(R"({ "stats": { "hull": -1 } })"));
    CHECK_THROWS(read(R"({ "script": "tests/lua/traits.lua", "behavior": { "on_kil": "count" } })"));
    CHECK_THROWS(read(R"({ "script": "tests/lua/traits.lua", "behavior": { "on_kill": "no_such_function" } })"));
    CHECK_THROWS(read(R"({ "script": "tests/lua/traits.lua", "abilities": [{ "name": "Vent" }] })"));
    CHECK_THROWS(read(R"({ "script": "tests/lua/traits.lua", "abilities": [{ "use": "vent" }] })"));
    CHECK_THROWS(read(R"({ "script": "tests/lua/traits.lua", "abilities": [{ "name": "Vent", "use": "vent", "key": "NoSuchKey" }] })"));
}

TEST(spells_and_turrets_do_nothing_by_being_held) {
    inventory::Inventory inventory;
    (void)inventory.store(inventory::Spell{});
    CHECK(items::traitsIn(inventory).empty());
}

TEST(a_trait_can_grow_during_a_run) {
    BareWorld bare;
    const auto ship = bare.makeShip();
    const auto seed = with("relic:seed", {.stats = {.hull = 1.1f, .speed = 0.8f}});
    (void)ship::setItemTraits(bare.ecs, ship, {seed});
    const auto hull = [&] { return bare.health(ship).max; };
    CHECK(std::abs(hull() - 110.f) < 1e-3f);
    ship::growTrait(bare.ecs, ship, "relic:seed", 1.f);
    CHECK(std::abs(hull() - 120.f) < 1e-3f && std::abs(bare.player(ship).maxSpeed - 160.f) < 1e-3f); // only the good in it grows
    CHECK(bare.health(ship).current == hull());

    // it stays grown whatever else the ship gets, and grows with its strength
    auto stronger = seed;
    stronger.strength = 1.5f;
    (void)ship::setItemTraits(bare.ecs, ship, {with("relic:other", {}), stronger});
    CHECK(std::abs(hull() - 130.f) < 1e-3f);
    // nothing for one it hasn't got, and never less than its file says
    ship::growTrait(bare.ecs, ship, "relic:nothing", 5.f);
    ship::growTrait(bare.ecs, ship, "relic:seed", -3.f);
    CHECK(std::abs(hull() - 115.f) < 1e-3f);
    ship::growTrait(bare.ecs, ship, "relic:seed", NAN);
    CHECK(std::abs(hull() - 115.f) < 1e-3f);
    // gone and come back, it is as grown as it was
    ship::growTrait(bare.ecs, ship, "relic:seed", 1.f);
    (void)ship::setItemTraits(bare.ecs, ship, {});
    CHECK(std::abs(hull() - 100.f) < 1e-3f);
    (void)ship::setItemTraits(bare.ecs, ship, {seed});
    CHECK(std::abs(hull() - 120.f) < 1e-3f && bare.traits(ship).items[0]->growth == 1.f);
}

TEST(a_trait_that_goes_and_comes_back_goes_on_where_it_was) {
    sol::state lua;
    BareWorld bare;
    auto ship = bare.makeShip();
    const auto power = with("shape:power", {});
    (void)ship::setItemTraits(bare.ecs, ship, {power});
    bare.traits(ship).items[0]->state->in(lua)["spent"] = true;
    bare.traits(ship).items[0]->growth = 0.5f;
    // a shape of the reactor that is opened, and closed again
    (void)ship::setItemTraits(bare.ecs, ship, {});
    CHECK(bare.traits(ship).items.empty() && bare.traits(ship).gone.size() == 1);
    (void)ship::setItemTraits(bare.ecs, ship, {power});
    CHECK(bare.traits(ship).items[0]->state->in(lua)["spent"].get_or(false) && bare.traits(ship).gone.empty());

    // open when the run was saved, and closed after it was carried on
    (void)ship::setItemTraits(bare.ecs, ship, {});
    const auto saved = engine::saves::saveComponents(bare.ecs, ship);
    ship = bare.makeShip();
    engine::saves::loadComponents(bare.ecs, ship, saved);
    CHECK(engine::saves::saveComponents(bare.ecs, ship) == saved);
    (void)ship::setItemTraits(bare.ecs, ship, {power});
    CHECK(bare.traits(ship).items[0]->state->in(lua)["spent"].get_or(false) && bare.traits(ship).items[0]->growth == 0.5f);
}
