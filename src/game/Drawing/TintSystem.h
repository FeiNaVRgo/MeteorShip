#ifndef METEORSHIP_TINTSYSTEM_H
#define METEORSHIP_TINTSYSTEM_H

#include <vector>

#include "engine/Core/Math.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Drawing/Tint.h"

namespace ms::drawing {
    // Runs tints, blinks and bubbles (Tint.h) out by simulation time, so they stop while the game is
    // paused, and removes each when its time is up. Keeps going after game over.
    class TintSystem : public engine::ecs::System {
        std::vector<engine::ecs::Entity> ended;

        template<typename Effect>
        void runOut(engine::ecs::ECS& ecs, const float deltaTime) {
            ended.clear();
            ecs.view<Effect>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [this, deltaTime](const engine::ecs::Entity entity, Effect& effect) {
                    if (!engine::core::countDown(effect.timeLeft, deltaTime)) ended.push_back(entity);
                });
            // after the view, which mustn't see its pool change
            for (const auto entity : ended) ecs.removeComponent<Effect>(entity);
        }

    public:
        [[nodiscard]] engine::ecs::SystemRole role() const override { return engine::ecs::SystemRole::Presentation; }

        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            runOut<Tint>(ecs, deltaTime);
            runOut<Blink>(ecs, deltaTime);
            runOut<Bubble>(ecs, deltaTime);
        }

        void reset() override { ended.clear(); }
    };
}

#endif //METEORSHIP_TINTSYSTEM_H
