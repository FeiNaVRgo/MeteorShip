#ifndef METEORSHIP_SHIPEVENTS_H
#define METEORSHIP_SHIPEVENTS_H

// The ship's events (raised with World::raise; see game/Combat/CombatEvents.h).

#include <SFML/System/Vector2.hpp>

#include "engine/Core/Name.h"
#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"

namespace ms::ship {
    // the ship was made at the start of a run: "spawn" effects ("player_spawn" first)
    struct MS_EVENT_WITH(.effects = "spawn") PlayerSpawned {
        engine::ecs::Entity entity;
        sf::Vector2f position;
    };

    // a pilot's ability was used: "ability" effects, on the ship
    struct MS_EVENT_WITH(.effects = "ability") AbilityUsed {
        engine::ecs::Entity entity; // the ship
        engine::core::Name ability; // its name
    };
}

#endif //METEORSHIP_SHIPEVENTS_H
