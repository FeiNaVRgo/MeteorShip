#include "game/Systems/Pickup/Pickups.h"

#include <stdexcept>
#include <string>
#include <utility>

#include "engine/Components/Drawable.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "game/Game.h"

namespace ms::systems {
    engine::ecs::Entity spawnPickup(engine::World& world, const sf::Vector2f position, const std::string_view sprite,
                            components::Pickup pickup, const PickupLook& look) {
        const auto* asset = world.getGame().getAssetManager().findSprite(sprite);
        if (!asset) throw std::runtime_error("spawn_pickup: no sprite asset '" + std::string(sprite) + "'");
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::components::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({look.scale, look.scale});
        engine::components::Drawable drawable;
        drawable.sprite = engine::graphics::AnimatedSprite::fromSprite(asset->sprite);
        drawable.glow = look.glow;
        ecs.addComponent<engine::components::Drawable>(entity, std::move(drawable));
        ecs.addComponent<components::Pickup>(entity, std::move(pickup));
        return entity;
    }
}
