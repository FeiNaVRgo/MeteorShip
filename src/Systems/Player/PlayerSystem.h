//
// Created by iformat on 10/10/26.
//

#ifndef METEORSHIP_PLAYERSYSTEM_H
#define METEORSHIP_PLAYERSYSTEM_H
#include <SFML/Window/Keyboard.hpp>

#include "Components/Health.h"
#include "Components/Player.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "UI/Console.h"
#include "Utility/UtiFuncs.h"

namespace ms::systems {
    // Thrust-based ship handling: W/S push the ship's Rigidbody forward/back, A/D
    // turn it, and the Rigidbody's drag lets it glide to a stop. MovementSystem
    // moves the ship.
    class PlayerSystem : public ecs::System {
    public:
        void update(float deltaTime) override {
            // keys typed into the console don't fly the ship
            if (ui::Console::isOpen()) return;
            auto& ecs = getWorld().getECS();
            ecs.view<components::Player, components::Transform, components::Rigidbody>()
                .each([&ecs, deltaTime](ecs::Entity const& entity,
                                        components::Player& player,
                                        components::Transform& transform,
                                        components::Rigidbody& body)
                {
                    // a destroyed ship takes no more input
                    if (const auto* health = ecs.tryGetComponent<components::Health>(entity);
                        health && health->dead) {
                        return;
                    }
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::A)) {
                        transform.rotate(sf::degrees(-player.turnRate * deltaTime));
                    }
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::D)) {
                        transform.rotate(sf::degrees(player.turnRate * deltaTime));
                    }
                    const auto forward = utility::angleToVector(transform.getRotation()).normalized();
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::W)) {
                        body.velocity += forward * player.thrust * deltaTime;
                    }
                    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Key::S)) {
                        body.velocity -= forward * player.reverseThrust * deltaTime;
                    }
                    if (body.velocity.lengthSquared() > player.maxSpeed * player.maxSpeed) {
                        body.velocity = body.velocity.normalized() * player.maxSpeed;
                    }
                }
            );
        }
    };
}

#endif //METEORSHIP_PLAYERSYSTEM_H
