// Game events: queued during a step in the world's EventDispatcher, handed to the
// EventBus at the end of it, where C++ and Lua (game.event_handler:on_<name>) listen.

#include <optional>

#include "TestFramework.h"
#include "engine/Events/EventBus.h"
#include "engine/Events/EventDispatcher.h"

using namespace ms;

TEST(new_game_events_reach_their_subscribers_after_the_step) {
    engine::EventBus bus;
    engine::EventDispatcher dispatcher;
    std::optional<engine::Event::EntityDamaged> damaged;
    std::optional<engine::Event::EnemySpawned> spawned;
    std::optional<engine::Event::WaveStarted> wave;
    const auto a = bus.subscribe<engine::Event::EntityDamaged>([&](const engine::Event::EntityDamaged& e) { damaged = e; });
    const auto b = bus.subscribe<engine::Event::EnemySpawned>([&](const engine::Event::EnemySpawned& e) { spawned = e; });
    const auto c = bus.subscribe<engine::Event::WaveStarted>([&](const engine::Event::WaveStarted& e) { wave = e; });

    dispatcher.push(engine::Event::EntityDamaged{.entity = 4, .source = 1, .amount = 12.f, .critical = true});
    dispatcher.push(engine::Event::EnemySpawned{.entity = 7});
    dispatcher.push(engine::Event::WaveStarted{.wave = 3});
    // nothing is delivered while the step runs
    CHECK(!damaged && !spawned && !wave);

    dispatcher.drainInto(bus);
    CHECK(damaged && damaged->entity == 4 && damaged->source == 1 && damaged->amount == 12.f && damaged->critical);
    CHECK(spawned && spawned->entity == 7);
    CHECK(wave && wave->wave == 3);
    CHECK(dispatcher.empty());
}
