#ifndef METEORSHIP_BAREWORLD_H
#define METEORSHIP_BAREWORLD_H

// A world for tests of what a ship is and does: nothing is drawn in it, and no window opens.
// What is in it may hold Lua functions (a trait's hooks), so a test with a Lua state makes that
// first: it has to be there still when the world goes.

#include <SFML/Graphics/RenderWindow.hpp>

#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/RenderPipeline.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Player.h"
#include "game/Ship/Traits.h"

namespace ms::test {
    struct BareWorld {
        sf::RenderWindow window;
        engine::graphics::RenderPipeline pipeline;
        engine::World world{window, pipeline};
        engine::ecs::ECS& ecs = world.getECS();

        // a ship as its file makes it, before anything is on it
        engine::ecs::Entity makeShip() {
            const auto ship = ecs.createEntity();
            ecs.addComponent<ship::Player>(ship, ship::Player{.thrust = 300.f, .reverseThrust = 100.f, .turnRate = 180.f, .maxSpeed = 200.f});
            ecs.addComponent<combat::Health>(ship, combat::Health{.current = 100.f, .max = 100.f});
            ecs.addComponent<inventory::PickupReach>(ship, inventory::PickupReach{.tuning = {.magnetRadius = 50.f}});
            ship::startTraits(ecs, ship);
            return ship;
        }

        combat::Health& health(const engine::ecs::Entity ship) { return ecs.getComponent<combat::Health>(ship); }
        ship::Player& player(const engine::ecs::Entity ship) { return ecs.getComponent<ship::Player>(ship); }
        ship::Abilities& abilities(const engine::ecs::Entity ship) { return ecs.getComponent<ship::Abilities>(ship); }
        ship::Traits& traits(const engine::ecs::Entity ship) { return ecs.getComponent<ship::Traits>(ship); }
    };
}

#endif //METEORSHIP_BAREWORLD_H
