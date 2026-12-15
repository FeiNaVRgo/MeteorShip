#ifndef METEORSHIP_ENEMYNODES_H
#define METEORSHIP_ENEMYNODES_H

// MeteorShip's behavior tree nodes, for the engine's registry
// (engine/Behavior/BehaviorTreeRegistry.h): the C++ ones (IsPlayerVisible, RotateTowards,
// MoveForward, MoveTowards) and the Lua ones (LuaBehaviorNode.h).

namespace ms {
    class Game;
}
namespace ms::engine::behavior {
    class BehaviorTreeRegistry;
}

namespace ms::enemies::behavior {
    void registerNodes(engine::behavior::BehaviorTreeRegistry& registry, Game& game);
}

#endif //METEORSHIP_ENEMYNODES_H
