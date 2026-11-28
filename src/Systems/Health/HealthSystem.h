#ifndef METEORSHIP_HEALTHSYSTEM_H
#define METEORSHIP_HEALTHSYSTEM_H

#include <algorithm>

#include "Components/Health.h"
#include "Components/Player.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "Events/Event.h"

namespace ms::systems {
    // Reports every entity whose health ran out. Damage itself is applied elsewhere
    // (HitResponseSystem, Lua), so any damage source kills. Enemies and other
    // entities get EntityDied and are removed; the player gets EntityDied and
    // PlayerDied and stays in the world so the scene can show game over.
    class HealthSystem : public ecs::System {
    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            world.getECS().view<components::Health>().each(
                [&world, deltaTime](const ecs::Entity entity, components::Health& health) {
                    if (health.invulnerableFor > 0.f) {
                        health.invulnerableFor = std::max(0.f, health.invulnerableFor - deltaTime);
                    }
                    if (health.dead || !health.isDepleted()) {
                        return;
                    }
                    health.dead = true;
                    auto& dispatcher = world.getEventDispatcher();
                    dispatcher.push(Event::EntityDied{.entity = entity, .killer = health.lastAttacker});
                    if (world.getECS().hasComponent<components::Player>(entity)) {
                        dispatcher.push(Event::PlayerDied{.entity = entity});
                    } else {
                        dispatcher.push(Event::RemoveEntity(entity));
                    }
                });
        }
    };
}

#endif //METEORSHIP_HEALTHSYSTEM_H
