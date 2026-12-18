#ifndef METEORSHIP_HEALTHSYSTEM_H
#define METEORSHIP_HEALTHSYSTEM_H

#include <vector>

#include <algorithm>

#include "game/Combat/Health.h"
#include "game/Combat/CombatEvents.h"
#include "game/Ship/Player.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "game/Combat/Queries.h"
#include "engine/Events/Event.h"
#include "engine/Core/Math.h"

namespace ms::combat {
    // Reports every entity whose health ran out. Damage itself is applied elsewhere
    // (HitResponseSystem, Lua), so any damage source kills. Enemies and other
    // entities get EntityDied and are removed; the player gets EntityDied and
    // PlayerDied and stays in the world so the scene can show game over. Also says when
    // an entity can be hurt again (InvulnerabilityEnded).
    class HealthSystem : public engine::ecs::System {
        struct Death {
            engine::ecs::Entity entity;
            engine::ecs::Entity killer;
            bool player;
        };
        std::vector<Death> died;
        std::vector<engine::ecs::Entity> recovered;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            died.clear();
            recovered.clear();
            ecs.view<Health>().each([&ecs, deltaTime, this](const engine::ecs::Entity entity, Health& health) {
                const bool wasInvulnerable = health.invulnerableFor > 0.f;
                engine::core::countDown(health.invulnerableFor, deltaTime);
                if (wasInvulnerable && health.invulnerableFor <= 0.f && !health.dead) recovered.push_back(entity);
                if (health.dead || !health.isDepleted()) return;
                health.dead = true;
                died.push_back({entity, health.lastAttacker, ecs.hasComponent<ship::Player>(entity)});
            });
            // after the view, because their effects add entities
            for (const auto& [entity, killer, player] : died) {
                // "death" effects while it is still there; then it is removed after the step
                world.raise(EntityDied{.entity = entity, .killer = killer,
                                       .position = positionOf(ecs, entity).value_or(sf::Vector2f{})});
                if (player) {
                    world.raise(PlayerDied{.entity = entity});
                } else {
                    world.queueRemoval(entity);
                }
            }
            for (const auto entity : recovered) world.raise(InvulnerabilityEnded{.entity = entity});
        }

        void reset() override {
            died.clear();
            recovered.clear();
        }
    };
}

#endif //METEORSHIP_HEALTHSYSTEM_H
