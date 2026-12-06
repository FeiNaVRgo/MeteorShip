#ifndef METEORSHIP_GRAVITYSYSTEM_H
#define METEORSHIP_GRAVITYSYSTEM_H

#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/ECS/System.h"
#include "game/Components/Gravity.h"

namespace ms::systems {
    // Every GravityWell pulls every Rigidbody within its reach towards it, each step,
    // before MovementSystem moves them: ships, enemies, shots, rocks and loot alike.
    // Neither wells nor anything frozen in a dormant chunk is pulled.
    //
    // A well with a Horizon (a black hole) swallows whatever comes closer to it than its
    // radius: first the "swallow" action runs on it (the well's own "swallow" effects if
    // its kind gave it some, details.source = the well), then a ship or an enemy takes
    // Gravity damage of more than its health, which kills it however it is protected, and
    // anything else (a shot, a rock, scrap, a dropped item) is removed.
    class GravitySystem : public engine::ecs::System {
        struct Well {
            engine::ecs::Entity entity;
            sf::Vector2f position;
            components::GravityWell well;
            bool swallows; // it has a Horizon
        };
        struct Swallowed {
            engine::ecs::Entity entity;
            engine::ecs::Entity hole;
            sf::Vector2f position;
        };
        // scratch, kept between steps
        std::vector<Well> wells;
        std::vector<Swallowed> swallowed;

        void swallow(const Swallowed& meal);

    public:
        void update(float deltaTime) override;
        void reset() override {
            wells.clear();
            swallowed.clear();
        }
    };
}

#endif //METEORSHIP_GRAVITYSYSTEM_H
