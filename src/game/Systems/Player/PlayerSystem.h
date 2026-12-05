//
// Created by iformat on 10/10/26.
//

#ifndef METEORSHIP_PLAYERSYSTEM_H
#define METEORSHIP_PLAYERSYSTEM_H
#include <vector>

#include <SFML/Window/Keyboard.hpp>

#include "Components/Health.h"
#include "Components/Player.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "UI/Console.h"
#include "Systems/Queries.h"
#include "Utility/Math.h"

namespace ms::systems {
    // The built-in ship handling: W/S push the ship's Rigidbody forward/back, A/D turn
    // it, and its speed is capped at Player::maxSpeed; the Rigidbody's drag lets it
    // glide to a stop. Lua controllers call it as context:fly_default().
    inline void flyWithKeyboard(ecs::ECS& ecs, const ecs::Entity ship, const float deltaTime) {
        auto* player = ecs.tryGetComponent<components::Player>(ship);
        auto* transform = ecs.tryGetComponent<components::Transform>(ship);
        auto* body = ecs.tryGetComponent<components::Rigidbody>(ship);
        if (!player || !transform || !body) return;
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A)) {
            transform->rotate(sf::degrees(-player->turnRate * deltaTime));
        }
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D)) {
            transform->rotate(sf::degrees(player->turnRate * deltaTime));
        }
        const auto forward = utility::angleToVector(transform->getRotation()).normalized();
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W)) {
            body->velocity += forward * player->thrust * deltaTime;
        }
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S)) {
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
    class PlayerSystem : public ecs::System {
        std::vector<ecs::Entity> ships;

    public:
        void update(const float deltaTime) override {
            // keys typed into the console don't fly the ship
            if (ui::Console::isOpen()) return;
            auto& world = getWorld();
            auto& ecs = world.getECS();
            // collected first: a controller may add entities (effects, shots), which
            // must not happen while the view walks the components
            ships.clear();
            ecs.view<components::Player, components::Transform, components::Rigidbody>().each(
                [&](const ecs::Entity entity, const components::Player&, const components::Transform&,
                    const components::Rigidbody&) {
                    // a destroyed ship takes no more input
                    if (!isDead(ecs, entity)) ships.push_back(entity);
                });

            for (const auto ship : ships) {
                const auto* player = ecs.tryGetComponent<components::Player>(ship);
                if (!player) continue;
                if (player->controller) {
                    // a copy: the controller may change the ship's components
                    const auto controller = player->controller;
                    components::ShipContext context{.world = world, .entity = ship, .deltaTime = deltaTime};
                    if (controller(context)) continue;
                }
                flyWithKeyboard(ecs, ship, deltaTime);
            }
        }

        void reset() override { ships.clear(); }
    };
}

#endif //METEORSHIP_PLAYERSYSTEM_H
