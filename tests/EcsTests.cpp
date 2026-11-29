#include "TestFramework.h"

#include "Components/Health.h"
#include "Components/Enemy.h"
#include "Components/Player.h"
#include "Systems/Queries.h"
#include "ECS/ECS.h"

using namespace ms;

namespace {
    struct Position { int x = 0; };
    struct Speed { float value = 0.f; };

    void registerAll(ecs::ECS& world) {
        world.registerComponent<Position>();
        world.registerComponent<Speed>();
        world.registerComponent<components::Player>();
        world.registerComponent<components::Enemy>();
    }
}

TEST(reused_entity_slot_gets_a_new_version) {
    ecs::ECS world;
    registerAll(world);
    const auto first = world.createEntity();
    world.destroyEntity(first);
    const auto second = world.createEntity();
    CHECK(ecs::indexOf(first) == ecs::indexOf(second));
    CHECK(first != second);
    CHECK(!world.isEntityAlive(first));
    CHECK(world.isEntityAlive(second));
}

TEST(stale_handle_does_not_see_new_components) {
    ecs::ECS world;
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
    ecs::ECS world;
    registerAll(world);
    const auto a = world.createEntity();
    world.addComponent<Position>(a);
    const auto b = world.createEntity();
    world.addComponent<Position>(b);
    world.addComponent<Speed>(b);
    int both = 0;
    world.view<Position, Speed>().each([&both](ecs::Entity, Position&, Speed&) { ++both; });
    int positions = 0;
    world.view<Position>().each([&positions](ecs::Entity, Position&) { ++positions; });
    CHECK(both == 1);
    CHECK(positions == 2);
}

TEST(count_matches_what_a_view_visits) {
    ecs::ECS world;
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
    ecs::ECS world;
    registerAll(world);
    for (int i = 0; i < 10; ++i) world.addComponent<Position>(world.createEntity());
    world.clear();
    CHECK(world.getAliveCount() == 0);
    const auto fresh = world.createEntity();
    CHECK(!world.hasComponent<Position>(fresh));
}

TEST(team_follows_player_and_enemy_components) {
    ecs::ECS world;
    registerAll(world);
    const auto player = world.createEntity();
    world.addComponent<components::Player>(player);
    const auto enemy = world.createEntity();
    world.addComponent<components::Enemy>(enemy);
    const auto rock = world.createEntity();
    CHECK(systems::teamOf(world, player) == components::Team::Player);
    CHECK(systems::teamOf(world, enemy) == components::Team::Enemy);
    CHECK(systems::teamOf(world, rock) == components::Team::Neutral);
    world.destroyEntity(enemy);
    CHECK(systems::teamOf(world, enemy) == components::Team::Neutral);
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
    ecs::ECS world; // nothing registered: pools are made on first use
    const auto entity = world.createEntity();
    world.addComponent<Unregistered>(entity, Unregistered{5});
    world.addComponent<Speed>(entity);
    CHECK(world.getComponent<Unregistered>(entity).value == 5);
    world.destroyEntity(entity);
    const auto reused = world.createEntity();
    CHECK(ecs::indexOf(reused) == ecs::indexOf(entity));
    CHECK(!world.hasComponent<Unregistered>(reused));
    int left = 0;
    world.view<Unregistered>().each([&left](ecs::Entity, Unregistered&) { ++left; });
    CHECK(left == 0);
    // a type the world never used reads as empty
    struct NeverUsed {};
    int none = 0;
    world.view<NeverUsed>().each([&none](ecs::Entity, NeverUsed&) { ++none; });
    CHECK(none == 0);
}
