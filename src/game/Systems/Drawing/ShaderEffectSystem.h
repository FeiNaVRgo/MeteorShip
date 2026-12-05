#ifndef METEORSHIP_SHADEREFFECTSYSTEM_H
#define METEORSHIP_SHADEREFFECTSYSTEM_H

#include <algorithm>
#include <vector>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/ShaderEffects.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "game/Systems/Queries.h"

namespace ms::systems {
    // Ages the timed shader effects on entities and drops the finished ones; an
    // entity left with no material and no effects loses the component.
    class ShaderEffectSystem : public engine::ecs::System {
    public:
        [[nodiscard]] engine::ecs::SystemRole role() const override { return engine::ecs::SystemRole::Presentation; }

        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            std::vector<engine::ecs::Entity> empty;
            ecs.view<engine::components::ShaderEffects>(engine::ecs::exclude<engine::components::Dormant>).each(
                [&](const engine::ecs::Entity entity, engine::components::ShaderEffects& effects) {
                    for (auto& effect : effects.timed) effect.elapsed += deltaTime;
                    std::erase_if(effects.timed, [](const engine::graphics::ShaderEffect& effect) { return effect.finished(); });
                    if (effects.timed.empty() && !effects.material) empty.push_back(entity);
                });
            for (const auto entity : empty) ecs.removeComponent<engine::components::ShaderEffects>(entity);
            // screen effects that follow something (a boss's distortion, a gravity well)
            getWorld().getRenderPipeline().followEntities(
                [&ecs](const engine::ecs::Entity entity) { return positionOf(ecs, entity); });
        }
    };
}

#endif //METEORSHIP_SHADEREFFECTSYSTEM_H
