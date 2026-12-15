#ifndef METEORSHIP_BEHAVIORSYSTEM_H
#define METEORSHIP_BEHAVIORSYSTEM_H

#include <vector>

#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Behavior/TreeTicking.h"

namespace ms::engine::behavior {
    // Ticks every entity's behavior tree once per step, with the step's time in its
    // context (see tickBehaviorTrees for what a tree may do while it ticks). Context is the
    // type the trees' blackboards keep their context as (BTContext.h).
    template<TreeContext Context = BTContext>
    class BehaviorSystem : public ecs::System {
        std::vector<DueTree> due;

    public:
        void update(const float deltaTime) override {
            tickBehaviorTrees<Context>(getWorld().getECS(), deltaTime, due);
        }

        void reset() override { due.clear(); }
    };
}

#endif //METEORSHIP_BEHAVIORSYSTEM_H
