//
// Created by iformat on 10/24/26.
//

#ifndef METEORSHIP_BTCONTEXT_H
#define METEORSHIP_BTCONTEXT_H
#include <concepts>
#include <memory>

#include "engine/ECS/World.h"

namespace ms::engine::behavior {
    // the blackboard entry a tree's context is kept under; the tree's nodes read it as an
    // input port of this name
    inline constexpr const char* ContextKey = "bt_context";

    // What a behavior tree's nodes know about where they run: the world, the entity whose
    // tree it is, and how long this step is (BehaviorSystem sets it before every tick).
    // A game that tells its nodes more derives its own context from this one and ticks its
    // trees with it: BehaviorSystem<MyContext>.
    struct BTContext {
        std::weak_ptr<World> world;
        ecs::Entity entity = ecs::NullEntity;
        float deltaTime = 0.f;
    };

    // a context a tree can tick with: copyable, with the step's time to set
    template<typename Context>
    concept TreeContext = std::copyable<Context> && requires(Context context, float deltaTime) {
        context.deltaTime = deltaTime;
    };
}

#endif //METEORSHIP_BTCONTEXT_H
