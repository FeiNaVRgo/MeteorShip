#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "TestFramework.h"

#include "game/Components/Health.h"
#include "game/Components/Enemy.h"
#include "game/Components/Player.h"
#include "game/Systems/Queries.h"
#include "engine/ECS/ECS.h"

using namespace ms;

namespace {
    struct Position { int x = 0; };
    struct Speed { float value = 0.f; };

    void registerAll(engine::ecs::ECS& world) {
        world.registerComponent<Position>();
        world.registerComponent<Speed>();
        world.registerComponent<components::Player>();
        world.registerComponent<components::Enemy>();
    }
}

TEST(reused_entity_slot_gets_a_new_version) {
    engine::ecs::ECS world;
    registerAll(world);
    const auto first = world.createEntity();
    world.destroyEntity(first);
    const auto second = world.createEntity();
    CHECK(engine::ecs::indexOf(first) == engine::ecs::indexOf(second));
    CHECK(first != second);
    CHECK(!world.isEntityAlive(first));
    CHECK(world.isEntityAlive(second));
}

TEST(stale_handle_does_not_see_new_components) {
    engine::ecs::ECS world;
    registerAll(world);
    const auto first = world.createEntity();
    world.addComponent<Position>(first, Position{1});
    world.destroyEntity(first);
    const auto second = world.createEntity();
    world.addComponent<Position>(second, Position{2});
    CHECK(!world.hasComponent<Position>(first));
    CHECK(world.tryGetComponent<Position>(first) == nullptr);
    CHECK(world.getComponent<Position>(second).x == 2);
}

TEST(view_visits_only_entities_with_every_component) {
    engine::ecs::ECS world;
    registerAll(world);
    const auto a = world.createEntity();
    world.addComponent<Position>(a);
    const auto b = world.createEntity();
    world.addComponent<Position>(b);
    world.addComponent<Speed>(b);
    int both = 0;
    world.view<Position, Speed>().each([&both](engine::ecs::Entity, Position&, Speed&) { ++both; });
    int positions = 0;
    world.view<Position>().each([&positions](engine::ecs::Entity, Position&) { ++positions; });
    CHECK(both == 1);
    CHECK(positions == 2);
}

TEST(count_matches_what_a_view_visits) {
    engine::ecs::ECS world;
    registerAll(world);
    CHECK(world.count<Position>() == 0);
    const auto a = world.createEntity();
    world.addComponent<Position>(a);
    const auto b = world.createEntity();
    world.addComponent<Position>(b);
    world.addComponent<Speed>(b);
    CHECK(world.count<Position>() == 2);
    CHECK(world.count<Speed>() == 1);
    CHECK((world.count<Position, Speed>() == 1));
    world.destroyEntity(b);
    CHECK(world.count<Position>() == 1);
    CHECK(world.count<Speed>() == 0);
}

TEST(clear_empties_the_world) {
    engine::ecs::ECS world;
    registerAll(world);
    for (int i = 0; i < 10; ++i) world.addComponent<Position>(world.createEntity());
    world.clear();
    CHECK(world.getAliveCount() == 0);
    const auto fresh = world.createEntity();
    CHECK(!world.hasComponent<Position>(fresh));
}

TEST(team_follows_player_and_enemy_components) {
    engine::ecs::ECS world;
    registerAll(world);
    const auto player = world.createEntity();
    world.addComponent<components::Player>(player);
    const auto enemy = world.createEntity();
    world.addComponent<components::Enemy>(enemy);
    const auto rock = world.createEntity();
    CHECK(systems::teamOf(world, player) == engine::components::Team::Player);
    CHECK(systems::teamOf(world, enemy) == engine::components::Team::Enemy);
    CHECK(systems::teamOf(world, rock) == engine::components::Team::Neutral);
    world.destroyEntity(enemy);
    CHECK(systems::teamOf(world, enemy) == engine::components::Team::Neutral);
}

TEST(invulnerability_ignores_damage_until_it_runs_out) {
    components::Health health{.current = 100.f, .max = 100.f, .invulnerabilityTime = 0.5f};
    CHECK(health.applyDamage(10.f));
    CHECK(health.current == 90.f);
    CHECK(!health.applyDamage(10.f)); // still invulnerable
    CHECK(health.current == 90.f);
    health.invulnerableFor = 0.f;     // HealthSystem counts this down
    CHECK(health.applyDamage(200.f));
    CHECK(health.current == 0.f);
    CHECK(health.isDepleted());
    health.heal(500.f);
    CHECK(health.current == health.max);
}

TEST(unregistered_component_is_removed_with_its_entity) {
    struct Unregistered { int value = 0; };
    engine::ecs::ECS world; // nothing registered: pools are made on first use
    const auto entity = world.createEntity();
    world.addComponent<Unregistered>(entity, Unregistered{5});
    world.addComponent<Speed>(entity);
    CHECK(world.getComponent<Unregistered>(entity).value == 5);
    world.destroyEntity(entity);
    const auto reused = world.createEntity();
    CHECK(engine::ecs::indexOf(reused) == engine::ecs::indexOf(entity));
    CHECK(!world.hasComponent<Unregistered>(reused));
    int left = 0;
    world.view<Unregistered>().each([&left](engine::ecs::Entity, Unregistered&) { ++left; });
    CHECK(left == 0);
    // a type the world never used reads as empty
    struct NeverUsed {};
    int none = 0;
    world.view<NeverUsed>().each([&none](engine::ecs::Entity, NeverUsed&) { ++none; });
    CHECK(none == 0);
}

// A view marks the pools it walks: adding to them, removing from them or destroying an
// entity in them would move what the loop is reading (ECS audit, ECS4), so it throws.
TEST(a_view_refuses_to_add_to_or_remove_from_the_pools_it_walks) {
    engine::ecs::ECS world;
    std::vector<engine::ecs::Entity> made;
    for (int i = 0; i < 4; ++i) {
        made.push_back(world.createEntity());
        world.addComponent<Position>(made.back(), Position{i});
        world.addComponent<Speed>(made.back());
    }
    int visited = 0;
    world.view<Position, Speed>().each([&](const engine::ecs::Entity entity, Position&, Speed&) {
        ++visited;
        if (entity != made[0]) return;
        CHECK_THROWS(world.addComponent<Position>(world.createEntity()));
        CHECK_THROWS(world.addComponent<Speed>(world.createEntity()));
        CHECK_THROWS(world.removeComponent<Position>(made[2]));
        CHECK_THROWS(world.removeComponent<Speed>(entity));
        // destroying throws before removing anything: no half-destroyed entity
        CHECK_THROWS(world.destroyEntity(made[3]));
        CHECK(world.isEntityAlive(made[3]));
        CHECK(world.hasComponent<Position>(made[3]) && world.hasComponent<Speed>(made[3]));
    });
    CHECK(visited == 4);
    CHECK((world.count<Position, Speed>() == 4));
}

TEST(a_view_allows_value_changes_replacements_and_other_pools) {
    struct Marker { int value = 0; };
    engine::ecs::ECS world;
    const auto first = world.createEntity();
    const auto second = world.createEntity();
    world.addComponent<Position>(first, Position{1});
    world.addComponent<Position>(second, Position{2});
    world.view<Position>(engine::ecs::exclude<Speed>).each([&](const engine::ecs::Entity entity, Position& position) {
        // the entity already has one: the new value lands where the reference points
        world.addComponent<Position>(entity, Position{position.x + 100});
        position.x *= 10;
        // other pools, the excluded one included, may change freely
        world.addComponent<Marker>(world.createEntity());
        if (entity == first) world.addComponent<Speed>(second);
    });
    CHECK(world.getComponent<Position>(first).x == 1010);
    // the second one was excluded by the time its turn came
    CHECK(world.getComponent<Position>(second).x == 2);
    CHECK(world.count<Marker>() == 1);
}

TEST(a_view_releases_its_pools_when_done_even_after_a_throw) {
    engine::ecs::ECS world;
    world.addComponent<Position>(world.createEntity());
    CHECK_THROWS(world.view<Position>().each([](engine::ecs::Entity, Position&) { throw std::runtime_error("boom"); }));
    world.addComponent<Position>(world.createEntity());
    // nested views over the same pool: the outer one still guards after the inner one ends
    bool outerStillGuarded = false;
    world.view<Position>().each([&](engine::ecs::Entity, Position&) {
        world.view<Position>().each([](engine::ecs::Entity, Position&) {});
        try {
            world.addComponent<Position>(world.createEntity());
        } catch (const std::logic_error&) {
            outerStillGuarded = true;
        }
    });
    CHECK(outerStillGuarded);
    world.addComponent<Position>(world.createEntity());
    CHECK(world.count<Position>() == 3);
}

TEST(for_each_guards_its_pool_too) {
    engine::ecs::ECS world;
    world.addComponent<Position>(world.createEntity());
    bool threw = false;
    world.forEach<Position>([&](engine::ecs::Entity, Position&) {
        try {
            world.addComponent<Position>(world.createEntity());
        } catch (const std::logic_error&) {
            threw = true;
        }
    });
    CHECK(threw);
    CHECK(world.count<Position>() == 1);
}

namespace {
    template<int N>
    struct NumberedComponent { int value = N; };

    template<int... Ns>
    void addNumbered(engine::ecs::ECS& world, const engine::ecs::Entity entity, std::integer_sequence<int, Ns...>) {
        (world.addComponent<NumberedComponent<Ns>>(entity), ...);
    }

    template<int... Ns>
    bool hasAllNumbered(engine::ecs::ECS& world, const engine::ecs::Entity entity, std::integer_sequence<int, Ns...>) {
        return (world.hasComponent<NumberedComponent<Ns>>(entity) && ...);
    }
}

// there used to be a limit of 32 component types per program (ECS8)
TEST(any_number_of_component_types_can_be_used) {
    engine::ecs::ECS world;
    const auto entity = world.createEntity();
    addNumbered(world, entity, std::make_integer_sequence<int, 48>{});
    CHECK((hasAllNumbered(world, entity, std::make_integer_sequence<int, 48>{})));
    CHECK(world.getComponent<NumberedComponent<47>>(entity).value == 47);
    world.destroyEntity(entity);
    const auto reused = world.createEntity();
    CHECK(!world.hasComponent<NumberedComponent<47>>(reused));
}

TEST(a_stored_entity_keeps_its_handle_and_comes_back_whole) {
    engine::ecs::ECS world;
    const auto entity = world.createEntity();
    world.addComponent<Position>(entity, Position{7});
    world.addComponent<Speed>(entity, Speed{2.5f});
    // a move-only component goes along too
    world.addComponent<std::unique_ptr<int>>(entity, std::make_unique<int>(42));
    const auto other = world.createEntity();
    world.addComponent<Position>(other, Position{1});

    auto stored = world.storeEntity(entity);
    CHECK(stored.entity == entity);
    CHECK(stored.components.size() == 3);
    CHECK(stored.bytes() >= sizeof(Position) + sizeof(Speed));
    // still alive, but with nothing on it: no view or count sees it
    CHECK(world.isEntityAlive(entity));
    CHECK(!world.hasComponent<Position>(entity) && !world.hasComponent<Speed>(entity));
    CHECK(world.count<Position>() == 1);
    // and its slot isn't handed out again meanwhile
    CHECK(engine::ecs::indexOf(world.createEntity()) != engine::ecs::indexOf(entity));

    CHECK(world.restoreEntity(stored));
    CHECK(stored.components.empty());
    CHECK(world.getComponent<Position>(entity).x == 7);
    CHECK(world.getComponent<Speed>(entity).value == 2.5f);
    CHECK(*world.getComponent<std::unique_ptr<int>>(entity) == 42);
    CHECK(world.getComponent<Position>(other).x == 1);
    CHECK(world.count<Position>() == 2);
}

TEST(a_stored_entity_destroyed_meanwhile_is_not_restored) {
    engine::ecs::ECS world;
    const auto entity = world.createEntity();
    world.addComponent<Position>(entity, Position{3});
    auto stored = world.storeEntity(entity);
    world.destroyEntity(entity);
    const auto reused = world.createEntity(); // same slot, new version
    CHECK(engine::ecs::indexOf(reused) == engine::ecs::indexOf(entity));
    CHECK(!world.restoreEntity(stored));
    CHECK(stored.components.empty());
    CHECK(!world.hasComponent<Position>(reused));
    // storing a dead entity stores nothing
    CHECK(world.storeEntity(entity).components.empty());
}

TEST(restoring_replaces_what_the_entity_was_given_while_stored) {
    engine::ecs::ECS world;
    const auto entity = world.createEntity();
    world.addComponent<Position>(entity, Position{5});
    auto stored = world.storeEntity(entity);
    world.addComponent<Position>(entity, Position{9});
    world.addComponent<Speed>(entity, Speed{1.f});
    CHECK(world.restoreEntity(stored));
    CHECK(world.getComponent<Position>(entity).x == 5);
    CHECK(world.hasComponent<Speed>(entity)); // what it had no stored value for stays
}

TEST(storing_and_restoring_refuse_while_a_view_walks_the_pools) {
    engine::ecs::ECS world;
    const auto walker = world.createEntity();
    world.addComponent<Position>(walker);
    const auto entity = world.createEntity();
    world.addComponent<Position>(entity, Position{4});
    world.addComponent<Speed>(entity);
    auto stored = world.storeEntity(entity);
    world.view<Position>().each([&](const engine::ecs::Entity, Position&) {
        CHECK_THROWS(world.storeEntity(walker));
        CHECK(world.hasComponent<Position>(walker)); // nothing taken
        CHECK_THROWS(world.restoreEntity(stored));
    });
    CHECK(!world.hasComponent<Speed>(entity)); // nothing put back either
    CHECK(world.restoreEntity(stored));
    CHECK(world.getComponent<Position>(entity).x == 4 && world.hasComponent<Speed>(entity));
}
