#ifndef METEORSHIP_PICKUP_H
#define METEORSHIP_PICKUP_H

#include <functional>
#include <string>

#include <SFML/System/Vector2.hpp>

#include "ECS/Entity.h"

namespace ms {
    class World;
}

namespace ms::components {
    // What a custom pickup's on_collect gets (Lua: PickupContext).
    struct PickupContext {
        World& world;
        ecs::Entity pickup{}; // the pickup being collected
        ecs::Entity ship{};   // the ship flying over it
        sf::Vector2f position{};
    };

    // Something lying in space: a spell an enemy dropped, scrap for the shop, or one a
    // script made (world:spawn_pickup). Flying over it collects it; magnetic ones also
    // drift towards a ship close by. It disappears on its own after a while.
    struct Pickup {
        std::string spellId;
        int scrap = 0;          // above 0: scrap worth this much instead of a spell
        float lifeLeft = 15.f;  // seconds
        bool taken = false;
        bool magnetic = false;  // drifts to a ship within PickupTuning::magnetRadius (scrap does)
        // A script's pickup: runs when the ship flies over it instead of the spell /
        // scrap handling; returns whether it was taken (false leaves it lying there).
        std::function<bool(PickupContext&)> onCollect;
    };

    // How the ship collects things ("pickups" in player_ship.json).
    struct PickupTuning {
        float pickupRadius = 30.f;   // "radius": px; flying this close collects it
        float blinkTime = 3.f;       // "blink_time": pickups blink for this long before they vanish
        float magnetRadius = 180.f;  // "magnet_radius": px; magnetic pickups drift in from this close
        float magnetSpeed = 420.f;   // "magnet_speed": px/s
        float spinSpeed = 90.f;      // degrees/s
    };
}

#endif //METEORSHIP_PICKUP_H
