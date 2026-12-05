#ifndef METEORSHIP_ANIMATIONSYSTEM_H
#define METEORSHIP_ANIMATIONSYSTEM_H

#include <algorithm>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Drawable.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "engine/Utility/Math.h"

namespace ms::engine::systems {
    // Steps every animated sprite by simulation time, so animations run at the same
    // speed at any frame rate and stop while the game is paused. One-shot animations
    // (loop = false) remove their entity when they finish.
    class AnimationSystem : public ecs::System {
    public:
        [[nodiscard]] ecs::SystemRole role() const override { return ecs::SystemRole::Presentation; }

        void update(const float deltaTime) override {
            auto& world = getWorld();
            world.getECS().view<components::Drawable>(ecs::exclude<components::Dormant>).each(
                [&world, deltaTime](const ecs::Entity entity, components::Drawable& drawable) {
                    utility::countDown(drawable.tintFor, deltaTime);
                    utility::countDown(drawable.blinkFor, deltaTime);
                    if (!drawable.sprite) return;
                    auto& sprite = *drawable.sprite;
                    const bool wasFinished = sprite.finished;
                    sprite.update(deltaTime);
                    if (!wasFinished && sprite.finished && !sprite.loop) {
                        world.queueRemoval(entity);
                    }
                });
        }
    };
}

#endif //METEORSHIP_ANIMATIONSYSTEM_H
