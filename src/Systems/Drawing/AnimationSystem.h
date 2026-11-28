#ifndef METEORSHIP_ANIMATIONSYSTEM_H
#define METEORSHIP_ANIMATIONSYSTEM_H

#include <algorithm>

#include "Components/Drawable.h"
#include "ECS/ECS.h"
#include "ECS/World.h"
#include "Events/Event.h"

namespace ms::systems {
    // Steps every animated sprite by simulation time, so animations run at the same
    // speed at any frame rate and stop while the game is paused. One-shot animations
    // (loop = false) remove their entity when they finish.
    class AnimationSystem : public ecs::System {
    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            world.getECS().view<components::Drawable>().each(
                [&world, deltaTime](const ecs::Entity entity, components::Drawable& drawable) {
                    if (drawable.flashFor > 0.f) drawable.flashFor = std::max(0.f, drawable.flashFor - deltaTime);
                    if (!drawable.sprite) return;
                    auto& sprite = *drawable.sprite;
                    const bool wasFinished = sprite.finished;
                    sprite.update(deltaTime);
                    if (!wasFinished && sprite.finished && !sprite.loop) {
                        world.getEventDispatcher().push(Event::RemoveEntity(entity));
                    }
                });
        }
    };
}

#endif //METEORSHIP_ANIMATIONSYSTEM_H
