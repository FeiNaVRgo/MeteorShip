#ifndef METEORSHIP_SHADEREFFECTSYSTEM_H
#define METEORSHIP_SHADEREFFECTSYSTEM_H

#include <algorithm>
#include <vector>

#include "Components/ChunkMember.h"
#include "Components/ShaderEffects.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Systems/Queries.h"

namespace ms::systems {
    // Ages the timed shader effects on entities and drops the finished ones; an
    // entity left with no material and no effects loses the component.
    class ShaderEffectSystem : public ecs::System {
    public:
        void update(const float deltaTime) override {
            auto& ecs = getWorld().getECS();
            std::vector<ecs::Entity> empty;
            ecs.view<components::ShaderEffects>(ecs::exclude<components::Dormant>).each(
                [&](const ecs::Entity entity, components::ShaderEffects& effects) {
                    for (auto& effect : effects.timed) effect.elapsed += deltaTime;
                    std::erase_if(effects.timed, [](const graphics::ShaderEffect& effect) { return effect.finished(); });
                    if (effects.timed.empty() && !effects.material) empty.push_back(entity);
                });
            for (const auto entity : empty) ecs.removeComponent<components::ShaderEffects>(entity);
            // screen effects that follow something (a boss's distortion, a gravity well)
            getWorld().getRenderPipeline().followEntities(
                [&ecs](const ecs::Entity entity) { return positionOf(ecs, entity); });
        }
    };
}

#endif //METEORSHIP_SHADEREFFECTSYSTEM_H
