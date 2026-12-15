#include "game/Inventory/Pickups.h"

#include <stdexcept>
#include <string>
#include <utility>

#include "engine/Graphics/Drawable.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Assets/AssetManager.h"

namespace ms::inventory {
    engine::ecs::Entity spawnPickup(engine::World& world, const sf::Vector2f position, const std::string_view sprite,
                            Pickup pickup, const PickupLook& look) {
        const auto* asset = world.service<engine::assets::AssetManager>().findSprite(sprite);
        if (!asset) throw std::runtime_error("spawn_pickup: no sprite asset '" + std::string(sprite) + "'");
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::ecs::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({look.scale, look.scale});
        engine::graphics::Drawable drawable;
        drawable.sprite = engine::graphics::AnimatedSprite::fromSprite(asset->sprite);
        drawable.glow = look.glow;
        ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
        ecs.addComponent<Pickup>(entity, std::move(pickup));
        return entity;
    }
}
