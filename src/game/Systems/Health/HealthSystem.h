#ifndef METEORSHIP_HEALTHSYSTEM_H
#define METEORSHIP_HEALTHSYSTEM_H

#include <vector>

#include <algorithm>

#include "game/Components/Health.h"
#include "game/Components/Player.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "game/Systems/Drawing/Actions.h"
#include "engine/Events/Event.h"
#include "engine/Utility/Math.h"

namespace ms::systems {
    // Reports every entity whose health ran out. Damage itself is applied elsewhere
    // (HitResponseSystem, Lua), so any damage source kills. Enemies and other
    // entities get EntityDied and are removed; the player gets EntityDied and
    // PlayerDied and stays in the world so the scene can show game over.
    class HealthSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> recovered;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            recovered.clear();
            world.getECS().view<components::Health>().each(
                [&world, deltaTime, this](const engine::ecs::Entity entity, components::Health& health) {
                    const bool wasInvulnerable = health.invulnerableFor > 0.f;
                    engine::utility::countDown(health.invulnerableFor, deltaTime);
                    if (wasInvulnerable && health.invulnerableFor <= 0.f && !health.dead) recovered.push_back(entity);
                    if (health.dead || !health.isDepleted()) {
                        return;
                    }
                    health.dead = true;
                    auto& dispatcher = world.getEventDispatcher();
                    dispatcher.push(engine::Event::EntityDied{.entity = entity, .killer = health.lastAttacker});
                    if (world.getECS().hasComponent<components::Player>(entity)) {
                        dispatcher.push(engine::Event::PlayerDied{.entity = entity});
                    } else {
                        world.queueRemoval(entity);
                    }
                });
            // after the view, because effects add entities
            for (const auto entity : recovered) triggerAction(world, "invulnerable_end", entity);
        }

        void reset() override { recovered.clear(); }
    };
}

#endif //METEORSHIP_HEALTHSYSTEM_H
