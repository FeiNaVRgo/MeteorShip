#ifndef METEORSHIP_SLOWSYSTEM_H
#define METEORSHIP_SLOWSYSTEM_H

#include <vector>

#include "engine/ECS/ECS.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Combat/Slowed.h"

namespace ms::combat {
    // Counts down what slows things (Slowed.h). Runs before anything moves.
    class SlowSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> changed;

    public:
        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            changed.clear();
            ecs.view<Slowed>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [this, deltaTime](const engine::ecs::Entity entity, Slowed& slowed) {
                    for (auto& slow : slowed.slows) slow.timeLeft -= deltaTime;
                    // (one that never had any was made by a script: it goes too)
                    const auto ended = std::erase_if(slowed.slows, [](const Slowed::Slow& slow) { return slow.timeLeft <= 0.f; });
                    if (ended > 0 || slowed.slows.empty()) changed.push_back(entity);
                });
            // after the view, which mustn't see its pool change
            for (const auto entity : changed) settlePace(ecs, entity);
        }

        void reset() override { changed.clear(); }
    };
}

#endif //METEORSHIP_SLOWSYSTEM_H
