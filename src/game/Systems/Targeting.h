#ifndef METEORSHIP_TARGETING_H
#define METEORSHIP_TARGETING_H

// Finding things to shoot at, shared by the turrets and Lua (world:nearest_enemy).

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"

namespace ms::engine {
    class World;
}
namespace ms::systems {
    // The enemy closest to `origin`, or NullEntity. With onScreenOnly (what automatic
    // turrets use) only enemies inside the camera's view count. Searches outwards in
    // growing squares of the quadtree, so a close enemy is found without walking
    // every entity.
    [[nodiscard]] engine::ecs::Entity nearestEnemy(engine::World& world, sf::Vector2f origin, bool onScreenOnly = true);
}

#endif //METEORSHIP_TARGETING_H
