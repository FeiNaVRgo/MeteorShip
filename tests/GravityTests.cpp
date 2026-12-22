// The pull of black holes and the like (game/World/GravitySystem.h): who feels it, and that one the
// ship made (GravityWell::enemiesOnly) leaves the ship and everything else alone.

#include "TestFramework.h"

#include "BareWorld.h"
#include "engine/ECS/Transform.h"
#include "engine/Physics/Rigidbody.h"
#include "game/Combat/Projectile.h"
#include "game/Enemies/Enemy.h"
#include "game/World/Gravity.h"
#include "game/World/GravitySystem.h"

using namespace ms;

namespace {
    // a well in the middle, and things 100 px to the right of it
    struct Space : test::BareWorld {
        engine::ecs::Entity ship = makeShip(), enemy = ecs.createEntity(), shot = ecs.createEntity(), rock = ecs.createEntity();

        explicit Space(const bool enemiesOnly, const bool swallows = false) {
            world.registerSystem<world::GravitySystem>();
            const auto hole = ecs.createEntity();
            ecs.addComponent<engine::ecs::Transform>(hole);
            ecs.addComponent<world::GravityWell>(hole, world::GravityWell{.strength = 1000.f, .radius = swallows ? 150.f : 20.f, .reach = 500.f,
                                                                          .enemiesOnly = enemiesOnly});
            if (swallows) ecs.addComponent<world::Horizon>(hole);
            ecs.addComponent<enemies::Enemy>(enemy);
            ecs.addComponent<combat::Health>(enemy);
            ecs.addComponent<combat::Projectile>(shot);
            for (const auto entity : {ship, enemy, shot, rock}) {
                ecs.addComponent<engine::ecs::Transform>(entity).setPosition({100.f, 0.f});
                ecs.addComponent<engine::physics::Rigidbody>(entity);
            }
            ecs.update(0.1f);
        }
        [[nodiscard]] bool isPulled(const engine::ecs::Entity entity) { return ecs.getComponent<engine::physics::Rigidbody>(entity).velocity.x < 0.f; }
    };
}

TEST(a_black_hole_pulls_everything) {
    Space space(false);
    CHECK(space.isPulled(space.ship) && space.isPulled(space.enemy) && space.isPulled(space.shot) && space.isPulled(space.rock));
}

TEST(one_for_enemies_leaves_everything_else_alone) {
    Space space(true);
    CHECK(space.isPulled(space.enemy) && !space.isPulled(space.ship) && !space.isPulled(space.shot) && !space.isPulled(space.rock));
    // not even its horizon takes the ship
    Space deadly(true, true);
    CHECK(deadly.health(deadly.enemy).isDepleted() && !deadly.health(deadly.ship).isDepleted());
    Space usual(false, true);
    CHECK(usual.health(usual.ship).isDepleted());
}
