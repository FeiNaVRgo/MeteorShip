#include "game/Systems/Drawing/Effects.h"

#include <string>

#include "engine/Components/Drawable.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "engine/Utility/Log.h"

namespace ms::systems {
    void spawnEffect(engine::World& world, const std::string_view spriteName, const sf::Vector2f position,
                     const float scale, const float glow) {
        const auto* sprite = world.getGame().getAssetManager().findSprite(spriteName);
        if (!sprite) {
            engine::logging::writeOnce<engine::logging::Level::Warn>("effect " + std::string(spriteName),
                                                     "No sprite asset '{}' for an effect; it is skipped", spriteName);
            return;
        }
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::components::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({scale, scale});
        engine::components::Drawable drawable;
        drawable.sprite = sprite->createInstance();
        // an effect must end, even if its JSON forgot "loop": false
        drawable.sprite->loop = false;
        drawable.glow = glow;
        ecs.addComponent<engine::components::Drawable>(entity, std::move(drawable));
    }

    void playSound(engine::World& world, const std::string_view name, const float volume) {
        world.getGame().getAudio().play(name, volume);
    }

    void tintEntity(engine::World& world, const engine::ecs::Entity entity, const sf::Color color, const float duration,
                    const float glow) {
        if (auto* drawable = world.getECS().tryGetComponent<engine::components::Drawable>(entity)) {
            drawable->tintFor = duration;
            drawable->tintColor = color;
            drawable->tintGlow = glow;
        }
    }

    void blinkEntity(engine::World& world, const engine::ecs::Entity entity, const float alpha, const float duration,
                     const float rate) {
        if (auto* drawable = world.getECS().tryGetComponent<engine::components::Drawable>(entity)) {
            drawable->blinkFor = duration;
            drawable->blinkAlpha = alpha;
            drawable->blinkRate = rate;
        }
    }
}
