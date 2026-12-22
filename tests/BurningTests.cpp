// Being on fire (game/Combat/Burning.h): how often it hurts and for how long, what two fires make,
// who is credited, what it doesn't do, and which effects it shows.

#include "TestFramework.h"

#include <cmath>
#include <memory>
#include <vector>

#include "BareWorld.h"
#include "engine/Events/EventBus.h"
#include "game/Combat/Burning.h"
#include "game/Combat/BurningSystem.h"
#include "game/Combat/CombatEvents.h"
#include "game/Combat/Damage.h"

using namespace ms;

namespace {
    struct Fire : test::BareWorld {
        std::vector<combat::EntityDamaged> hits; // in order

        Fire() {
            world.registerSystem<combat::BurningSystem>();
            // at once, as effects hear it (until the world is gone)
            (void)world.getReactions().subscribe<combat::EntityDamaged>([this](const combat::EntityDamaged& hit) { hits.push_back(hit); });
        }

        engine::ecs::Entity target(const float hull = 100.f) {
            const auto entity = ecs.createEntity();
            ecs.addComponent<combat::Health>(entity, combat::Health{.current = hull, .max = hull});
            return entity;
        }
        void goOn(const float seconds) {
            const int steps = static_cast<int>(std::lround(seconds * 60.f));
            for (int step = 0; step < steps; ++step) ecs.update(1.f / 60.f);
        }
        [[nodiscard]] bool isBurning(const engine::ecs::Entity entity) { return ecs.hasComponent<combat::Burning>(entity); }
    };
}

TEST(a_fire_hurts_every_half_second_until_it_burns_out) {
    Fire fire;
    const auto enemy = fire.target();
    CHECK(combat::setOnFire(fire.ecs, enemy, 4.f, 3.f));
    fire.goOn(0.4f);
    CHECK(fire.hits.empty());
    fire.goOn(0.2f);
    CHECK(fire.hits.size() == 1 && fire.health(enemy).current == 98.f);
    CHECK(fire.hits[0].damageType == combat::DamageType::Fire && fire.hits[0].action.view() == "burn");
    fire.goOn(10.f);
    CHECK(fire.hits.size() == 6 && fire.health(enemy).current == 88.f && !fire.isBurning(enemy));
}

TEST(two_fires_make_the_hotter_and_longer_of_them) {
    Fire fire;
    const auto enemy = fire.target();
    CHECK(combat::setOnFire(fire.ecs, enemy, 4.f, 3.f) && combat::setOnFire(fire.ecs, enemy, 10.f, 1.f));
    const auto& burning = fire.ecs.getComponent<combat::Burning>(enemy);
    CHECK(burning.perSecond == 10.f && burning.hitsLeft == 6);
    // lit again all the time, it still hurts as often
    for (int time = 0; time < 20; ++time) {
        fire.goOn(0.1f);
        (void)combat::setOnFire(fire.ecs, enemy, 1.f, 3.f);
    }
    CHECK(fire.hits.size() >= 3 && fire.hits.size() <= 4);
}

TEST(whoever_lit_it_did_the_damage) {
    Fire fire;
    const auto ship = fire.makeShip();
    (void)ship::setItemTraits(fire.ecs, ship, {{"relic:ember", std::make_shared<const ship::Trait>(ship::Trait{.stats = {.damage = 1.5f}})}});
    const auto enemy = fire.target(5.f);
    CHECK(combat::setOnFire(fire.ecs, enemy, 4.f, 3.f, ship));
    fire.goOn(0.6f);
    CHECK(fire.hits.size() == 1 && fire.hits[0].source == ship && fire.hits[0].amount == 3.f); // its damage counts
    fire.goOn(0.5f);
    // burnt to death it is still on fire, for its killer's hooks to see (HealthSystem removes it)
    CHECK(fire.health(enemy).isDepleted() && fire.health(enemy).lastAttacker == ship && fire.isBurning(enemy));
}

TEST(some_things_dont_burn) {
    Fire fire;
    CHECK(!combat::setOnFire(fire.ecs, fire.ecs.createEntity(), 4.f, 3.f)); // no health
    const auto enemy = fire.target();
    CHECK(!combat::setOnFire(fire.ecs, enemy, 0.f, 3.f) && !combat::setOnFire(fire.ecs, enemy, 4.f, 0.f));
    CHECK(!combat::setOnFire(fire.ecs, enemy, NAN, 3.f) && !fire.isBurning(enemy));
    CHECK(combat::setOnFire(fire.ecs, enemy, 1.f, INFINITY)); // a script's "forever"
    const auto dead = fire.target();
    fire.health(dead).current = 0.f;
    CHECK(!combat::setOnFire(fire.ecs, dead, 4.f, 3.f));
    fire.ecs.destroyEntity(dead);
    CHECK(!combat::setOnFire(fire.ecs, dead, 4.f, 3.f));
}
