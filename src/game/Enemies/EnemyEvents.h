#ifndef METEORSHIP_ENEMYEVENTS_H
#define METEORSHIP_ENEMYEVENTS_H

#include "engine/ECS/Entity.h"

namespace ms::enemies {
    // an enemy was made (by a wave or Lua's world:spawn_enemy), after its on_spawn
    struct EnemySpawned {
        engine::ecs::Entity entity;
    };
}

#endif //METEORSHIP_ENEMYEVENTS_H
