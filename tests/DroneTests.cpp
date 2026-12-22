// Drones (game/Ship/Drone.h): that a ship has as many as are kept, that they fly with it and share the
// circle around it, and that they leave when nobody keeps them or the ship is gone.

#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "BareWorld.h"
#include "engine/ECS/Transform.h"
#include "game/Ship/Drone.h"
#include "game/Ship/DroneSystem.h"

using namespace ms;

namespace {
    struct Hangar : test::BareWorld {
        engine::ecs::Entity ship = makeShip();

        Hangar() {
            world.registerSystem<ship::DroneSystem>();
            ecs.addComponent<engine::ecs::Transform>(ship).setPosition({1000.f, 500.f});
        }
        [[nodiscard]] sf::Vector2f at(const engine::ecs::Entity entity) { return ecs.getComponent<engine::ecs::Transform>(entity).getPosition(); }
        // that long, with those kept every step
        void fly(const float seconds, const std::vector<const char*>& names) {
            for (int step = 0; step < static_cast<int>(std::lround(seconds * 60.f)); ++step) {
                for (const char* name : names) (void)ship::keepDrone(world, ship, name, "Drone-Guard");
                ecs.update(1.f / 60.f);
            }
        }
        [[nodiscard]] int count() {
            int drones = 0;
            ecs.view<ship::Drone>().each([&](const engine::ecs::Entity, const ship::Drone&) { ++drones; });
            return drones;
        }
    };
}

TEST(a_drone_is_there_for_as_long_as_it_is_kept) {
    Hangar hangar;
    const auto drone = ship::keepDrone(hangar.world, hangar.ship, "guard", "Drone-Guard");
    CHECK(hangar.at(drone) == hangar.at(hangar.ship));
    CHECK(ship::keepDrone(hangar.world, hangar.ship, "guard", "Drone-Guard") == drone); // the same one
    hangar.fly(3.f, {"guard"});
    CHECK(hangar.count() == 1 && hangar.ecs.isEntityAlive(drone));
    hangar.fly(0.4f, {});
    CHECK(hangar.count() == 1);
    hangar.fly(0.2f, {});
    CHECK(hangar.count() == 0);
}

TEST(drones_fly_with_their_ship_and_keep_apart) {
    Hangar hangar;
    hangar.fly(3.f, {"a", "b", "c"});
    std::vector<engine::ecs::Entity> drones;
    hangar.ecs.view<ship::Drone>().each([&](const engine::ecs::Entity entity, const ship::Drone&) { drones.push_back(entity); });
    CHECK(drones.size() == 3);
    const auto apart = [&] {
        float least = 1e9f;
        for (std::size_t i = 0; i < drones.size(); ++i) {
            for (std::size_t j = i + 1; j < drones.size(); ++j) least = std::min(least, (hangar.at(drones[i]) - hangar.at(drones[j])).length());
        }
        return least;
    };
    for (const auto drone : drones) {
        const float distance = (hangar.at(drone) - hangar.at(hangar.ship)).length();
        CHECK(distance > ship::Drone::Distance * 0.8f && distance < ship::Drone::Distance * 1.1f);
    }
    CHECK(apart() > ship::Drone::Distance * 1.3f);
    // the ship flies off, and they come along
    for (int step = 0; step < 120; ++step) {
        hangar.ecs.getComponent<engine::ecs::Transform>(hangar.ship).move({4.f, 0.f});
        hangar.fly(1.f / 60.f, {"a", "b", "c"});
    }
    for (const auto drone : drones) CHECK((hangar.at(drone) - hangar.at(hangar.ship)).length() < 120.f);
}

TEST(drones_leave_with_their_ship) {
    Hangar hangar;
    const auto other = hangar.makeShip();
    hangar.ecs.addComponent<engine::ecs::Transform>(other);
    hangar.fly(0.1f, {"guard"});
    (void)ship::keepDrone(hangar.world, other, "guard", "Drone-Guard"); // of the same name, but its own
    CHECK(hangar.count() == 2);
    hangar.ecs.destroyEntity(hangar.ship);
    hangar.ecs.update(1.f / 60.f);
    CHECK(hangar.count() == 1);
    CHECK(ship::keepDrone(hangar.world, hangar.ship, "guard", "Drone-Guard") == engine::ecs::NullEntity);
}
