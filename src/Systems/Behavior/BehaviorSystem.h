#ifndef METEORSHIP_BEHAVIORSYSTEM_H
#define METEORSHIP_BEHAVIORSYSTEM_H

#include "BTNodes/BTContext.h"
#include "Components/ChunkMember.h"
#include "Components/BehaviorTree.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Utility/Timing.h"

namespace ms::systems {
    // Ticks every entity's behavior tree once per step, with the step's time in its context.
    class BehaviorSystem : public ecs::System {
    public:
        // how long the last update took, for the F1 overlay
        float lastUpdateSeconds = 0.f;

        void update(const float deltaTime) override {
            lastUpdateSeconds = utility::measureSeconds([this, deltaTime] {
                getWorld().getECS().view<components::BehaviorTree>(ecs::exclude<components::Dormant>).each(
                    [deltaTime](ecs::Entity, components::BehaviorTree& behaviorTree) {
                        auto context = behaviorTree.blackboard->get<bt_nodes::BTContext>("bt_context");
                        context.deltaTime = deltaTime;
                        behaviorTree.blackboard->set("bt_context", context);
                        behaviorTree.BTTree.tickOnce();
                    });
            });
        }
    };
}

#endif //METEORSHIP_BEHAVIORSYSTEM_H
