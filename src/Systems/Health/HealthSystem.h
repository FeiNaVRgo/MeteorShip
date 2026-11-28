#ifndef METEORSHIP_HEALTHSYSTEM_H
#define METEORSHIP_HEALTHSYSTEM_H

#include "Components/Health.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "Events/Event.h"

namespace ms::systems {
    // Queues every entity whose health ran out for removal. Damage itself is
    // applied elsewhere (HitResponseSystem, Lua), so any damage source kills.
    class HealthSystem : public ecs::System {
    public:
        void update(float) override {
            auto& world = getWorld();
            world.getECS().view<components::Health>().each(
                [&world](const ecs::Entity entity, components::Health& health) {
                    if (health.dead || !health.isDepleted()) {
                        return;
                    }
                    health.dead = true;
                    world.getEventDispatcher().push(Event::RemoveEntity(entity));
                });
        }
    };
}

#endif //METEORSHIP_HEALTHSYSTEM_H
