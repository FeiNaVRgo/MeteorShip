#include "Effects.h"

#include <string>

#include "Components/Drawable.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Game.h"
#include "Utility/Log.h"

namespace ms::systems {
    void spawnEffect(World& world, const std::string_view spriteName, const sf::Vector2f position,
                     const float scale) {
        const auto* sprite = world.getGame().getAssetManager().findSprite(spriteName);
        if (!sprite) {
            logging::writeOnce<logging::Level::Warn>("effect " + std::string(spriteName),
                                                     "No sprite asset '{}' for an effect; it is skipped", spriteName);
            return;
        }
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<components::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({scale, scale});
        components::Drawable drawable;
        drawable.sprite = sprite->createInstance();
        // an effect must end, even if its JSON forgot "loop": false
        drawable.sprite->loop = false;
        drawable.glow = 1.f; // explosions and impacts bloom
        ecs.addComponent<components::Drawable>(entity, std::move(drawable));
    }

    void playSound(World& world, const std::string_view name, const float volume) {
        world.getGame().getAudio().play(name, volume);
    }

    void flashEntity(World& world, const ecs::Entity entity) {
        if (auto* drawable = world.getECS().tryGetComponent<components::Drawable>(entity)) {
            drawable->flashFor = HitFlashTime;
        }
    }
}
