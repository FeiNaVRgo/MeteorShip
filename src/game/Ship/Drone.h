#ifndef METEORSHIP_DRONE_H
#define METEORSHIP_DRONE_H

// Drones: small craft that fly around whoever has them. They only fly along (DroneSystem); what one
// does is for the script that keeps it to say, which asks for it again and again (keepDrone; Lua:
// world:keep_drone). One nobody asks for any more leaves. Nothing can hurt them, and they aren't
// saved: what keeps them makes them again.

#include <string>
#include <string_view>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/Entity.h"

namespace ms::engine {
    class World;
}

namespace ms::ship {
    struct MS_COMPONENT Drone {
        static constexpr float Patience = 0.5f; // s it stays without being asked for
        static constexpr float Distance = 54.f; // px from the one it flies around
        static constexpr float Scale = 1.75f;   // its sprite

        engine::ecs::Entity owner = engine::ecs::NullEntity;
        std::string name; // which of the owner's it is
        float timeLeft = Patience;
    };

    // The owner's drone of that name, made next to it when it has none yet, with that sprite. All of
    // an owner's share the circle around it, evenly and in the order of their names.
    engine::ecs::Entity keepDrone(engine::World& world, engine::ecs::Entity owner, std::string_view name, std::string_view sprite);
}

#endif //METEORSHIP_DRONE_H
