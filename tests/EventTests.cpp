// Game events: queued during a step in the world's EventDispatcher, handed to the
// EventBus at the end of it, where C++ and Lua (game.event_handler:on_<name>) listen.

#include <optional>

#include "TestFramework.h"
#include "Events/EventBus.h"
#include "Events/EventDispatcher.h"

using namespace ms;

TEST(new_game_events_reach_their_subscribers_after_the_step) {
    EventBus bus;
    EventDispatcher dispatcher;
    std::optional<Event::EntityDamaged> damaged;
    std::optional<Event::EnemySpawned> spawned;
    std::optional<Event::WaveStarted> wave;
    const auto a = bus.subscribe<Event::EntityDamaged>([&](const Event::EntityDamaged& e) { damaged = e; });
    const auto b = bus.subscribe<Event::EnemySpawned>([&](const Event::EnemySpawned& e) { spawned = e; });
    const auto c = bus.subscribe<Event::WaveStarted>([&](const Event::WaveStarted& e) { wave = e; });

    dispatcher.push(Event::EntityDamaged{.entity = 4, .source = 1, .amount = 12.f, .critical = true});
    dispatcher.push(Event::EnemySpawned{.entity = 7});
    dispatcher.push(Event::WaveStarted{.wave = 3});
    // nothing is delivered while the step runs
    CHECK(!damaged && !spawned && !wave);

    dispatcher.drainInto(bus);
    CHECK(damaged && damaged->entity == 4 && damaged->source == 1 && damaged->amount == 12.f && damaged->critical);
    CHECK(spawned && spawned->entity == 7);
    CHECK(wave && wave->wave == 3);
    CHECK(dispatcher.empty());
}
