// Game events: queued during a step in the world's EventDispatcher, handed to the
// EventBus at the end of it, where C++ and Lua (game.event_handler:on_<name>) listen.

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "engine/Scripting/sol_optional_compat.h"

#include <sol/sol.hpp>

#include "TestFramework.h"
#include "engine/Events/EventBus.h"
#include "engine/Scripting/lua_event_bindings.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "engine/Events/EventDispatcher.h"
#include "game/Combat/CombatEvents.h"
#include "game/Enemies/EnemyEvents.h"
#include "game/Run/RunEvents.h"
#include "game/Ship/ShipEvents.h"

using namespace ms;

TEST(new_game_events_reach_their_subscribers_after_the_step) {
    engine::EventBus bus;
    engine::EventDispatcher dispatcher;
    std::optional<combat::EntityDamaged> damaged;
    std::optional<enemies::EnemySpawned> spawned;
    std::optional<run::WaveStarted> wave;
    const auto a = bus.subscribe<combat::EntityDamaged>([&](const combat::EntityDamaged& e) { damaged = e; });
    const auto b = bus.subscribe<enemies::EnemySpawned>([&](const enemies::EnemySpawned& e) { spawned = e; });
    const auto c = bus.subscribe<run::WaveStarted>([&](const run::WaveStarted& e) { wave = e; });

    dispatcher.push(combat::EntityDamaged{.entity = 4, .source = 1, .amount = 12.f, .critical = true});
    dispatcher.push(enemies::EnemySpawned{.entity = 7});
    dispatcher.push(run::WaveStarted{.wave = 3});
    // nothing is delivered while the step runs
    CHECK(!damaged && !spawned && !wave);

    dispatcher.drainInto(bus);
    CHECK(damaged && damaged->entity == 4 && damaged->source == 1 && damaged->amount == 12.f && damaged->critical);
    CHECK(spawned && spawned->entity == 7);
    CHECK(wave && wave->wave == 3);
    CHECK(dispatcher.empty());
}

TEST(an_event_type_is_known_before_anyone_raises_it) {
    // the registry has every type C++ names, filled before main
    const auto& types = engine::EventRegistry::instance().types();
    const auto has = [&](const engine::EventType& type) { return std::ranges::find(types, &type) != types.end(); };
    CHECK(has(engine::eventType<run::WaveStarted>()));
    CHECK(has(engine::eventType<engine::Event::RemoveEntity>()));
    CHECK(engine::eventType<run::WaveStarted>().name == "WaveStarted");
    CHECK(engine::eventType<run::WaveStarted>().id != engine::eventType<enemies::EnemySpawned>().id);

    const engine::Event queued(run::WaveStarted{.wave = 5});
    CHECK(queued.is<run::WaveStarted>() && !queued.is<enemies::EnemySpawned>());
    CHECK(queued.getIf<run::WaveStarted>() && queued.getIf<run::WaveStarted>()->wave == 5);
    CHECK(queued.getIf<enemies::EnemySpawned>() == nullptr);
}

TEST(publishing_an_event_nobody_listens_to_does_nothing) {
    engine::EventBus bus;
    bus.publish(run::WaveStarted{.wave = 1});
    bus.publish(engine::Event(combat::PlayerDied{.entity = 2}));
    int heard = 0;
    const auto connection = bus.subscribe<combat::PlayerDied>([&](const combat::PlayerDied& e) { heard += static_cast<int>(e.entity); });
    bus.publish(engine::Event(combat::PlayerDied{.entity = 2}));
    bus.publish(run::WaveStarted{.wave = 1});
    CHECK(heard == 2);
}

namespace {
    // an event only this test raises: marked, so Lua sees it with its fields
    struct MS_EVENT_WITH(.lua_name = "test_ping") TestPingEvent {
        int count = 0;
        MS_LUA_MAYBE engine::ecs::Entity who = engine::ecs::NullEntity;
        MS_LUA_HIDDEN float secret = 0.f;
    };

    // and one that isn't: C++'s own
    struct TestQuietEvent {
        int count = 0;
    };
}

TEST(marked_events_describe_their_fields_and_unmarked_ones_dont) {
    const auto& ping = engine::eventType<TestPingEvent>();
    CHECK(ping.luaName == "test_ping");
    CHECK(ping.fields.size() == 3); // the hidden one too, for C++: Lua leaves it out
    CHECK(ping.fields[0].luaName == "count" && ping.fields[1].luaName == "who" && ping.fields[1].maybe);
    CHECK(ping.fields[2].name == "secret" && ping.fields[2].hidden);
    CHECK(ping.effects.empty());
    CHECK(engine::eventType<combat::EntityDamaged>().effects == "hit");
    CHECK(engine::eventType<TestQuietEvent>().luaName.empty());
    CHECK(engine::eventType<combat::EntityDied>().luaName == "entity_died");
    CHECK(engine::eventType<engine::Event::RemoveEntity>().luaName == "remove_entity");
}

TEST(lua_listens_to_marked_and_window_events) {
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    engine::scripting::lua_sfml_bind(lua);
    engine::scripting::lua_event_bind(lua);
    engine::EventBus bus;
    lua["bus"] = &bus;
    const auto run = [&](const char* code) { return lua.safe_script(code, sol::script_pass_on_error).valid(); };

    CHECK(run(R"(
        heard = {}
        bus:on_test_ping(function(event) heard.ping = event end)
        bus:on("entity_died", function(event) heard.died = event end)
        bus:on_key_pressed(function(event) heard.key = event end)
    )"));
    bus.publish(TestPingEvent{.count = 3, .who = 7, .secret = 1.f});
    bus.publish(combat::EntityDied{.entity = 5, .killer = engine::ecs::NullEntity});
    bus.publish(sf::Event::KeyPressed{.code = sf::Keyboard::Key::Escape});
    bus.publish(TestQuietEvent{.count = 1}); // nobody in Lua can listen
    CHECK(run("assert(heard.ping.count == 3 and heard.ping.who == 7 and heard.ping.secret == nil)"));
    CHECK(run("assert(heard.died.entity == 5 and heard.died.killer == nil)")); // MS_LUA_MAYBE: nobody credited
    CHECK(run("assert(heard.key.code == sf.Keyboard.Key.Escape and heard.key.shift == false)"));
    // the events table lists what each event carries
    CHECK(run("assert(events.test_ping[1] == 'count' and events.test_ping[2] == 'who' and #events.test_ping == 2)"));
    CHECK(run("assert(events.wave_started[1] == 'wave' and events.test_quiet_event == nil)"));
    CHECK(!run("bus:on('no_such_event', function() end)"));
    // a dropped connection hears nothing more
    CHECK(run(R"(
        count = 0
        local connection = bus:on_wave_started(function() count = count + 1 end)
        connection:disconnect()
    )"));
    bus.publish(run::WaveStarted{.wave = 2});
    CHECK(run("assert(count == 0)"));
}

TEST(a_bus_tells_listeners_to_every_event_with_its_type) {
    engine::EventBus bus;
    std::vector<std::string> heard;
    const auto connection = bus.subscribeAll([&](const engine::EventType& type, const void* data) {
        heard.push_back(std::string(type.name));
        if (type.id == engine::eventType<combat::EntityDamaged>().id) {
            CHECK(static_cast<const combat::EntityDamaged*>(data)->amount == 3.f);
        }
    });
    bus.publish(combat::EntityDamaged{.entity = 1, .amount = 3.f});
    bus.publish(engine::Event(run::WaveStarted{.wave = 2})); // queued ones too
    CHECK((heard == std::vector<std::string>{"EntityDamaged", "WaveStarted"}));
}

TEST(names_are_interned_and_reach_lua_as_strings) {
    const engine::core::Name dash("dash");
    CHECK(dash == engine::core::Name("dash") && dash.view() == "dash" && !dash.empty());
    CHECK(engine::core::Name().empty() && engine::core::Name("").empty());
    CHECK(!(dash == engine::core::Name("dart")));

    sol::state lua;
    lua.open_libraries(sol::lib::base);
    engine::scripting::lua_sfml_bind(lua);
    engine::scripting::lua_event_bind(lua);
    engine::EventBus bus;
    lua["bus"] = &bus;
    CHECK(lua.safe_script("bus:on_ability_used(function(e) heard = e end)", sol::script_pass_on_error).valid());
    bus.publish(ship::AbilityUsed{.entity = 4, .ability = engine::core::Name("dash")});
    CHECK(lua.safe_script("assert(heard.entity == 4 and heard.ability == 'dash')", sol::script_pass_on_error).valid());
}
