#ifndef METEORSHIP_ENEMYCONTEXT_H
#define METEORSHIP_ENEMYCONTEXT_H

#include <optional>

#include "engine/Behavior/BTContext.h"
#include "engine/ECS/Entity.h"

namespace ms::enemies::behavior {
    // What an enemy's behavior tree knows (its blackboard's bt_context): the engine's
    // world, entity and step time, and the player it was made to go after. The main scene
    // ticks enemy trees with it (BehaviorSystem<EnemyContext>); every game node reads it.
    struct EnemyContext : engine::behavior::BTContext {
        std::optional<engine::ecs::Entity> playerEntity;
    };
}

#endif //METEORSHIP_ENEMYCONTEXT_H
