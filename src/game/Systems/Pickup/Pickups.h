#ifndef METEORSHIP_PICKUPS_H
#define METEORSHIP_PICKUPS_H

// Making pickups from scripts (Lua: world:spawn_pickup). The scene's own drops (spells,
// scrap) are made by EntityFactory.

#include <string_view>

#include <SFML/System/Vector2.hpp>

#include "game/Components/Pickup.h"
#include "engine/ECS/Entity.h"

namespace ms::engine {
    class World;
}
namespace ms::systems {
    struct PickupLook {
        float scale = 2.f; // of the sprite
        float glow = 1.5f; // pickups stand out against the dark
    };

    // A pickup at `position` drawn with the sprite asset `sprite` (its first frame,
    // spinning like the others). Throws std::runtime_error when there is no such sprite.
    engine::ecs::Entity spawnPickup(engine::World& world, sf::Vector2f position, std::string_view sprite, components::Pickup pickup,
                            const PickupLook& look = {});
}

#endif //METEORSHIP_PICKUPS_H
