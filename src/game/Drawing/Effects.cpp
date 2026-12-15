#include "game/Drawing/Effects.h"

#include <string>

#include "engine/Graphics/Drawable.h"
#include "game/Drawing/Tint.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Audio/AudioManager.h"
#include "engine/Core/Log.h"

namespace ms::drawing {
    void spawnEffect(engine::World& world, const std::string_view spriteName, const sf::Vector2f position,
                     const float scale, const float glow) {
        const auto* sprite = world.service<engine::assets::AssetManager>().findSprite(spriteName);
        if (!sprite) {
            engine::log::writeOnce<engine::log::Level::Warn>("effect " + std::string(spriteName),
                                                     "No sprite asset '{}' for an effect; it is skipped", spriteName);
            return;
        }
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::ecs::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({scale, scale});
        engine::graphics::Drawable drawable;
        drawable.sprite = sprite->createInstance();
        // an effect must end, even if its JSON forgot "loop": false
        drawable.sprite->loop = false;
        drawable.glow = glow;
        ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
    }

    void playSound(engine::World& world, const std::string_view name, const float volume) {
        world.service<engine::audio::AudioManager>().play(name, volume);
    }

    void tintEntity(engine::World& world, const engine::ecs::Entity entity, const sf::Color color, const float duration,
                    const float glow) {
        auto& ecs = world.getECS();
        if (!ecs.hasComponent<engine::graphics::Drawable>(entity)) return;
        // a newer tint replaces a running one; one of no time ends it
        if (duration <= 0.f) {
            if (ecs.hasComponent<Tint>(entity)) ecs.removeComponent<Tint>(entity);
            return;
        }
        ecs.addComponent<Tint>(entity, Tint{.timeLeft = duration, .color = color, .glow = glow});
    }

    void blinkEntity(engine::World& world, const engine::ecs::Entity entity, const float alpha, const float duration,
                     const float rate) {
        auto& ecs = world.getECS();
        if (!ecs.hasComponent<engine::graphics::Drawable>(entity)) return;
        if (duration <= 0.f) {
            if (ecs.hasComponent<Blink>(entity)) ecs.removeComponent<Blink>(entity);
            return;
        }
        ecs.addComponent<Blink>(entity, Blink{.timeLeft = duration, .alpha = alpha, .rate = rate});
    }
}
