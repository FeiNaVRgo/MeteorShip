#ifndef METEORSHIP_ENEMYEVENTS_H
#define METEORSHIP_ENEMYEVENTS_H

// The enemies' events (raised with World::raise; see game/Combat/CombatEvents.h).

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"

namespace ms::enemies {
    // an enemy was made (by a wave or Lua's world:spawn_enemy), after its on_spawn: "spawn" effects
    struct MS_EVENT_WITH(.effects = "spawn") EnemySpawned {
        engine::ecs::Entity entity;
        sf::Vector2f position;
    };
}

#endif //METEORSHIP_ENEMYEVENTS_H
