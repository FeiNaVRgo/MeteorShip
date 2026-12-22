// Being slowed and frozen (game/Combat/Slowed.h): how much and for how long, what several slows
// make, who resists; and that everything an entity does goes at its pace (engine/ECS/Pace.h).

#include "TestFramework.h"

#include <cmath>
#include <memory>

#include "BareWorld.h"
#include "engine/Behavior/BehaviorTree.h"
#include "engine/Behavior/TreeTicking.h"
#include "engine/ECS/Pace.h"
#include "engine/ECS/Transform.h"
#include "engine/Files/Json.h"
#include "engine/Physics/MovementSystem.h"
#include "engine/Physics/Rigidbody.h"
#include "game/Combat/Damage.h"
#include "game/Combat/Projectile.h"
#include "game/Combat/ProjectileSystem.h"
#include "game/Combat/SlowSystem.h"
#include "game/Combat/Slowed.h"
#include "game/Content/DefinitionJson.h"

using namespace ms;

namespace {
    struct Cold : test::BareWorld {
        Cold() {
            world.registerSystem<combat::SlowSystem>();
            world.registerSystem<engine::physics::MovementSystem>();
        }

        // it flies right at 100 px/s
        engine::ecs::Entity flying() {
            const auto entity = ecs.createEntity();
            ecs.addComponent<combat::Health>(entity);
            ecs.addComponent<engine::ecs::Transform>(entity);
            ecs.addComponent<engine::physics::Rigidbody>(entity, engine::physics::Rigidbody{.velocity = {100.f, 0.f}});
            return entity;
        }
        void goOn(const float seconds) {
            const int steps = static_cast<int>(std::lround(seconds * 100.f));
            for (int step = 0; step < steps; ++step) ecs.update(0.01f);
        }
        [[nodiscard]] float xOf(const engine::ecs::Entity entity) { return ecs.getComponent<engine::ecs::Transform>(entity).getPosition().x; }
        [[nodiscard]] float slowOf(const engine::ecs::Entity entity) {
            const auto* slowed = ecs.tryGetComponent<combat::Slowed>(entity);
            return slowed ? slowed->amount : 0.f;
        }
    };

    bool about(const float value, const float wanted) { return std::abs(value - wanted) < 1.5f; }
}

TEST(what_is_slowed_moves_that_much_slower_for_as_long_as_it_lasts) {
    Cold cold;
    const auto enemy = cold.flying(), other = cold.flying();
    CHECK(combat::slowDown(cold.ecs, enemy, 0.4f, 1.f));
    CHECK(engine::ecs::paceOf(cold.ecs, enemy) == 0.6f && engine::ecs::paceOf(cold.ecs, other) == 1.f);
    cold.goOn(1.f);
    CHECK(about(cold.xOf(enemy), 60.f) && about(cold.xOf(other), 100.f));
    cold.goOn(1.f);
    CHECK(about(cold.xOf(enemy), 160.f));
    CHECK(!cold.ecs.hasComponent<combat::Slowed>(enemy) && !cold.ecs.hasComponent<engine::ecs::Pace>(enemy));
}

TEST(what_is_frozen_stands_still_and_goes_on_after) {
    Cold cold;
    const auto enemy = cold.flying();
    CHECK(combat::slowDown(cold.ecs, enemy, 1.f, 1.f) && cold.ecs.getComponent<combat::Slowed>(enemy).isFrozen());
    // pushed, it only goes once it can move again
    cold.ecs.getComponent<engine::physics::Rigidbody>(enemy).velocity = {200.f, 0.f};
    cold.goOn(0.9f);
    CHECK(cold.xOf(enemy) == 0.f);
    cold.goOn(1.1f);
    CHECK(about(cold.xOf(enemy), 200.f));
    CHECK(combat::slowDown(cold.ecs, enemy, 7.f, 1.f) && cold.slowOf(enemy) == 1.f); // no more than all of it
}

TEST(the_strongest_slow_counts_and_then_the_next) {
    Cold cold;
    const auto enemy = cold.flying();
    CHECK(combat::slowDown(cold.ecs, enemy, 0.3f, 3.f) && combat::slowDown(cold.ecs, enemy, 1.f, 1.f));
    CHECK(cold.slowOf(enemy) == 1.f);
    cold.goOn(1.5f);
    CHECK(cold.slowOf(enemy) == 0.3f);
    // a weaker and shorter one changes nothing, and the same again and again is one
    CHECK(combat::slowDown(cold.ecs, enemy, 0.2f, 1.f) && cold.slowOf(enemy) == 0.3f);
    for (int time = 0; time < 50; ++time) {
        CHECK(combat::slowDown(cold.ecs, enemy, 0.3f, 2.f));
        cold.goOn(0.05f);
    }
    CHECK(cold.ecs.getComponent<combat::Slowed>(enemy).slows.size() == 1);
    cold.goOn(2.1f);
    CHECK(cold.slowOf(enemy) == 0.f);
}

TEST(some_resist_being_slowed) {
    const auto read = [](boost::json::object says) {
        return engine::files::json::Reader(boost::json::object{{"resistances", std::move(says)}}, "sample.json").required<combat::Resistances>("resistances");
    };
    const auto boss = read({{"fire", 0.5}, {"slow", 0.4}});
    CHECK(boss.slow == 0.4f && boss.factorFor(combat::DamageType::Fire) == 0.5f && boss.factors.size() == 1);
    CHECK(read({{"fire", 0.5}}).slow == 1.f);
    CHECK_THROWS(read({{"slow", -1}}));

    Cold cold;
    const auto enemy = cold.flying();
    cold.ecs.addComponent<combat::Resistances>(enemy, boss);
    CHECK(combat::slowDown(cold.ecs, enemy, 1.f, 1.f) && cold.slowOf(enemy) == 0.4f); // never frozen
    const auto immune = cold.flying();
    cold.ecs.addComponent<combat::Resistances>(immune, read({{"slow", 0}}));
    CHECK(!combat::slowDown(cold.ecs, immune, 1.f, 1.f) && cold.slowOf(immune) == 0.f);
}

TEST(some_things_cant_be_slowed) {
    Cold cold;
    CHECK(!combat::slowDown(cold.ecs, cold.ecs.createEntity(), 0.5f, 1.f)); // it doesn't move
    const auto enemy = cold.flying();
    CHECK(!combat::slowDown(cold.ecs, enemy, 0.f, 1.f) && !combat::slowDown(cold.ecs, enemy, 0.5f, 0.f) && !combat::slowDown(cold.ecs, enemy, NAN, 1.f));
    cold.health(enemy).current = 0.f;
    CHECK(!combat::slowDown(cold.ecs, enemy, 0.5f, 1.f));
    cold.ecs.destroyEntity(enemy);
    CHECK(!combat::slowDown(cold.ecs, enemy, 0.5f, 1.f));
}

TEST(a_frozen_shot_hangs_there_and_keeps_its_life) {
    Cold cold;
    cold.world.registerSystem<combat::ProjectileSystem>();
    const auto shot = cold.ecs.createEntity();
    cold.ecs.addComponent<combat::Projectile>(shot, combat::Projectile{.lifeTime = 1.f});
    cold.ecs.addComponent<engine::ecs::Transform>(shot);
    cold.ecs.addComponent<engine::physics::Rigidbody>(shot, engine::physics::Rigidbody{.velocity = {100.f, 0.f}});
    CHECK(combat::slowDown(cold.ecs, shot, 1.f, 2.f));
    cold.goOn(1.9f);
    CHECK(cold.xOf(shot) == 0.f && cold.ecs.getComponent<combat::Projectile>(shot).lifeTime == 1.f);
    cold.goOn(0.6f);
    CHECK(about(cold.xOf(shot), 50.f) && !cold.ecs.getComponent<combat::Projectile>(shot).pendingRemoval);
}
