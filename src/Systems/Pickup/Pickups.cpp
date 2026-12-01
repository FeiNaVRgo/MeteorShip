#include "Pickups.h"

#include <stdexcept>
#include <string>
#include <utility>

#include "Components/Drawable.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Game.h"

namespace ms::systems {
    ecs::Entity spawnPickup(World& world, const sf::Vector2f position, const std::string_view sprite,
                            components::Pickup pickup, const PickupLook& look) {
        const auto* asset = world.getGame().getAssetManager().findSprite(sprite);
        if (!asset) throw std::runtime_error("spawn_pickup: no sprite asset '" + std::string(sprite) + "'");
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<components::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({look.scale, look.scale});
        components::Drawable drawable;
        drawable.sprite = graphics::AnimatedSprite::fromSprite(asset->sprite);
        drawable.glow = look.glow;
        ecs.addComponent<components::Drawable>(entity, std::move(drawable));
        ecs.addComponent<components::Pickup>(entity, std::move(pickup));
        return entity;
    }
}
