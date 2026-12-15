#include "game/Enemies/Behavior/Nodes.h"

#include "engine/Behavior/BehaviorTreeRegistry.h"
#include "game/Enemies/Behavior/IsPlayerVisible.h"
#include "game/Enemies/Behavior/LuaBehaviorNode.h"
#include "game/Enemies/Behavior/MoveForward.h"
#include "game/Enemies/Behavior/MoveTowards.h"
#include "game/Enemies/Behavior/RotateTowards.h"

namespace ms::enemies::behavior {
    void registerNodes(engine::behavior::BehaviorTreeRegistry& registry, Game& game) {
        registerLuaBehaviorNodes(registry.getFactory(), game);
        registry.registerNodes<IsPlayerVisible, RotateTowards, MoveForward, MoveTowards>();
    }
}
