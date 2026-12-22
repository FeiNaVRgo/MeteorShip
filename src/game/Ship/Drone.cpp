#include "game/Ship/Drone.h"

#include "engine/Assets/AssetManager.h"
#include "engine/Core/Log.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/Drawable.h"
#include "engine/Graphics/Light.h"

namespace ms::ship {
    engine::ecs::Entity keepDrone(engine::World& world, const engine::ecs::Entity owner, const std::string_view name,
                                  const std::string_view sprite) {
        auto& ecs = world.getECS();
        const auto* where = ecs.tryGetComponent<engine::ecs::Transform>(owner);
        if (!where) return engine::ecs::NullEntity;
        const auto position = where->getPosition();

        auto kept = engine::ecs::NullEntity;
        ecs.view<Drone>().each([&](const engine::ecs::Entity entity, Drone& drone) {
            if (drone.owner != owner || drone.name != name) return;
            drone.timeLeft = Drone::Patience;
            kept = entity;
        });
        if (kept != engine::ecs::NullEntity) return kept;

        const auto entity = ecs.createEntity();
        ecs.addComponent<Drone>(entity, Drone{.owner = owner, .name = std::string(name)});
        auto& transform = ecs.addComponent<engine::ecs::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({Drone::Scale, Drone::Scale});
        // small as it is, it carries a light to be seen by
        const engine::graphics::Light light{.color = {120, 255, 160}, .intensity = 0.8f, .radius = 46.f};
        ecs.addComponent<engine::graphics::Light>(entity, light);
        const auto* assets = world.getServices().find<engine::assets::AssetManager>();
        if (const auto* picture = assets ? assets->findSprite(sprite) : nullptr) {
            engine::graphics::Drawable drawable;
            drawable.sprite = picture->createInstance();
            drawable.layer = 1; // over the ship
            drawable.glow = 0.35f;
            ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
        } else {
            engine::log::writeOnce<engine::log::Level::Warn>("drone " + std::string(sprite),
                                                             "No sprite asset '{}' for a drone; it can't be seen", sprite);
        }
        return entity;
    }
}
