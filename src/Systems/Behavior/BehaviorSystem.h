//
// Created by iformat on 10/21/26.
//

#ifndef METEORSHIP_BEHAVIORSYSTEM_H
#define METEORSHIP_BEHAVIORSYSTEM_H
#include <chrono>

#include "BTNodes/BTContext.h"
#include "Components/BehaviorTree.h"
#include "ECS/ECS.h"
#include "ECS/World.h"

namespace ms::systems {
    class BehaviorSystem : public ecs::System {
    public:
        // how long the last update took, for the F1 overlay
        float lastUpdateSeconds = 0.f;

        void update(float deltaTime) override {
            const auto start = std::chrono::steady_clock::now();
            getWorld().getECS().view<components::BehaviorTree>().each(
                [deltaTime](ecs::Entity const&, components::BehaviorTree& behaviorTree) {
                    auto btContext = behaviorTree.blackboard->get<bt_nodes::BTContext>("bt_context");
                    btContext.deltaTime = deltaTime;
                    behaviorTree.blackboard->set("bt_context", btContext);
                    behaviorTree.BTTree.tickOnce();
            });
            lastUpdateSeconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        }
    };
}

#endif //METEORSHIP_BEHAVIORSYSTEM_H
