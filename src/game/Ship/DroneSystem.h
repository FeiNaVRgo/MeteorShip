#ifndef METEORSHIP_DRONESYSTEM_H
#define METEORSHIP_DRONESYSTEM_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string>
#include <tuple>
#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/ECS/System.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "game/Ship/Drone.h"

namespace ms::ship {
    // Flies the drones (Drone.h) around their owners, slowly circling and a little behind when an
    // owner is fast, and removes those nobody keeps any more. It doesn't turn them: they look where
    // their script had them look last.
    class DroneSystem : public engine::ecs::System {
        struct Flying {
            engine::ecs::Entity owner;
            std::string name;
            engine::ecs::Entity entity;
        };
        std::vector<Flying> flying;
        std::vector<engine::ecs::Entity> leaving;
        float turned = 0.f; // radians the circles have gone round

    public:
        void update(const float deltaTime) override {
            constexpr float TurnRate = 0.9f; // radians/s
            constexpr float Follow = 7.f;    // how much of the way to its place it makes per second, roughly
            auto& ecs = getWorld().getECS();
            turned = std::fmod(turned + TurnRate * deltaTime, 2.f * std::numbers::pi_v<float>);
            flying.clear();
            leaving.clear();
            ecs.view<Drone>().each([&](const engine::ecs::Entity entity, Drone& drone) {
                drone.timeLeft -= deltaTime;
                if (drone.timeLeft <= 0.f || !ecs.hasComponent<engine::ecs::Transform>(drone.owner)) leaving.push_back(entity);
                else flying.push_back({drone.owner, drone.name, entity});
            });
            std::ranges::sort(flying, {}, [](const Flying& one) { return std::tie(one.owner, one.name); });
            const float share = 1.f - std::exp(-Follow * deltaTime);
            constexpr float Round = 2.f * std::numbers::pi_v<float>;
            for (std::size_t first = 0; first < flying.size();) {
                std::size_t end = first;
                while (end < flying.size() && flying[end].owner == flying[first].owner) ++end;
                const auto middle = ecs.getComponent<engine::ecs::Transform>(flying[first].owner).getPosition();
                for (std::size_t i = first; i < end; ++i) {
                    const float angle = turned + Round * static_cast<float>(i - first) / static_cast<float>(end - first);
                    const auto place = middle + sf::Vector2f(std::cos(angle), std::sin(angle)) * Drone::Distance;
                    auto& transform = ecs.getComponent<engine::ecs::Transform>(flying[i].entity);
                    transform.move((place - transform.getPosition()) * share);
                }
                first = end;
            }
            for (const auto entity : leaving) ecs.destroyEntity(entity);
        }

        void reset() override {
            flying.clear();
            leaving.clear();
            turned = 0.f;
        }
    };
}

#endif //METEORSHIP_DRONESYSTEM_H
