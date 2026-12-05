#ifndef METEORSHIP_BEHAVIORSYSTEM_H
#define METEORSHIP_BEHAVIORSYSTEM_H

#include <vector>

#include "ECS/System.h"
#include "ECS/World.h"
#include "Systems/Behavior/TreeTicking.h"
#include "Utility/Timing.h"

namespace ms::systems {
    // Ticks every entity's behavior tree once per step, with the step's time in its
    // context (see tickBehaviorTrees for what a tree may do while it ticks).
    class BehaviorSystem : public ecs::System {
        std::vector<DueTree> due;

    public:
        // how long the last update took, for the F1 overlay
        float lastUpdateSeconds = 0.f;

        void update(const float deltaTime) override {
            lastUpdateSeconds = utility::measureSeconds(
                [this, deltaTime] { tickBehaviorTrees(getWorld().getECS(), deltaTime, due); });
        }

        void reset() override { due.clear(); }
    };
}

#endif //METEORSHIP_BEHAVIORSYSTEM_H
