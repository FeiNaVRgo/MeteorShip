//
// Created by iformat on 10/10/26.
//

#ifndef METEORSHIP_PLAYERSYSTEM_H
#define METEORSHIP_PLAYERSYSTEM_H
#include <vector>

#include <SFML/Window/Keyboard.hpp>

#include "game/Combat/Health.h"
#include "game/Ship/Controls.h"
#include "game/Ship/Player.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "ui/Console.h"
#include "game/Combat/Queries.h"
#include "engine/Core/Math.h"

namespace ms::ship {
    // The built-in ship handling: thrust/reverse (W/S unless the player changed them, see
    // Controls.h) push the ship's Rigidbody forward/back, turn_left/turn_right (A/D) turn
    // it, and its speed is capped at Player::maxSpeed; the Rigidbody's drag lets it
    // glide to a stop. Lua controllers call it as context:fly_default().
    inline void flyWithKeyboard(engine::World& world, const engine::ecs::Entity ship, const float deltaTime) {
        auto& ecs = world.getECS();
        auto* player = ecs.tryGetComponent<Player>(ship);
        auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(ship);
        auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(ship);
        if (!player || !transform || !body) return;
        const auto& controls = controlsOf(world);
        if (controls.isDown("turn_left")) {
            transform->rotate(sf::degrees(-player->turnRate * deltaTime));
        }
        if (controls.isDown("turn_right")) {
            transform->rotate(sf::degrees(player->turnRate * deltaTime));
        }
        const auto forward = engine::core::angleToVector(transform->getRotation()).normalized();
        if (controls.isDown("thrust")) {
            body->velocity += forward * player->thrust * deltaTime;
        }
        if (controls.isDown("reverse")) {
            body->velocity -= forward * player->reverseThrust * deltaTime;
        }
        if (body->velocity.lengthSquared() > player->maxSpeed * player->maxSpeed) {
            body->velocity = body->velocity.normalized() * player->maxSpeed;
        }
    }

    // Flies the player's ship once per step: its controller (player_ship.json
    // "controller", a Lua function) when it has one, else the built-in W/A/S/D
    // handling. A controller that is missing or failed hands back to the built-in
    // handling. MovementSystem then moves the ship.
    class PlayerSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> ships;

    public:
        void update(const float deltaTime) override {
            // keys typed into the console don't fly the ship
            if (ui::Console::isOpen()) return;
            auto& world = getWorld();
            auto& ecs = world.getECS();
            // collected first: a controller may add entities (effects, shots), which
            // must not happen while the view walks the components
            ships.clear();
            ecs.view<Player, engine::ecs::Transform, engine::physics::Rigidbody>().each(
                [&](const engine::ecs::Entity entity, const Player&, const engine::ecs::Transform&,
                    const engine::physics::Rigidbody&) {
                    // a destroyed ship takes no more input
                    if (!combat::isDead(ecs, entity)) ships.push_back(entity);
                });

            for (const auto ship : ships) {
                const auto* player = ecs.tryGetComponent<Player>(ship);
                if (!player) continue;
                if (player->controller) {
                    // a copy: the controller may change the ship's components
                    const auto controller = player->controller;
                    ShipContext context{.world = world, .entity = ship, .deltaTime = deltaTime};
                    if (controller(context)) continue;
                }
                flyWithKeyboard(world, ship, deltaTime);
            }
        }

        void reset() override { ships.clear(); }
    };
}

#endif //METEORSHIP_PLAYERSYSTEM_H
