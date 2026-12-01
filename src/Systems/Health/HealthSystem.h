#ifndef METEORSHIP_HEALTHSYSTEM_H
#define METEORSHIP_HEALTHSYSTEM_H

#include <vector>

#include <algorithm>

#include "Components/Health.h"
#include "Components/Player.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "Systems/Drawing/Actions.h"
#include "Events/Event.h"
#include "Utility/Math.h"

namespace ms::systems {
    // Reports every entity whose health ran out. Damage itself is applied elsewhere
    // (HitResponseSystem, Lua), so any damage source kills. Enemies and other
    // entities get EntityDied and are removed; the player gets EntityDied and
    // PlayerDied and stays in the world so the scene can show game over.
    class HealthSystem : public ecs::System {
        std::vector<ecs::Entity> recovered;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            recovered.clear();
            world.getECS().view<components::Health>().each(
                [&world, deltaTime, this](const ecs::Entity entity, components::Health& health) {
                    const bool wasInvulnerable = health.invulnerableFor > 0.f;
                    utility::countDown(health.invulnerableFor, deltaTime);
                    if (wasInvulnerable && health.invulnerableFor <= 0.f && !health.dead) recovered.push_back(entity);
                    if (health.dead || !health.isDepleted()) {
                        return;
                    }
                    health.dead = true;
                    auto& dispatcher = world.getEventDispatcher();
                    dispatcher.push(Event::EntityDied{.entity = entity, .killer = health.lastAttacker});
                    if (world.getECS().hasComponent<components::Player>(entity)) {
                        dispatcher.push(Event::PlayerDied{.entity = entity});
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
