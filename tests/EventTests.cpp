// Game events: queued during a step in the world's EventDispatcher, handed to the
// EventBus at the end of it, where C++ and Lua (game.event_handler:on_<name>) listen.

#include <algorithm>
#include <optional>

#include "TestFramework.h"
#include "engine/Events/EventBus.h"
#include "engine/Events/EventDispatcher.h"
#include "game/Combat/CombatEvents.h"
#include "game/Enemies/EnemyEvents.h"
#include "game/Run/RunEvents.h"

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
