#ifndef METEORSHIP_TREETICKING_H
#define METEORSHIP_TREETICKING_H

#include <memory>
#include <vector>

#include "engine/BTNodes/BTContext.h"
#include "engine/Components/BehaviorTree.h"
#include "engine/Components/ChunkMember.h"
#include "engine/ECS/ECS.h"

namespace ms::engine::systems {
    // a tree due to tick this step, with a share of it so it outlives its component
    struct DueTree {
        ecs::Entity entity;
        std::shared_ptr<BT::Tree> tree;
    };

    // Ticks every awake entity's behavior tree once, with deltaTime in its context.
    //
    // The trees are collected in the view and ticked after it: a tree's Lua nodes may
    // spawn enemies, whose trees move the pool, or remove trees, and neither may happen
    // while a view walks the pool (ECS audit, ECS1). Each tree ticks on its own share, so
    // it runs to the end of its tick even if its Lua removes or replaces it. Trees added
    // during the step first tick on the next one; a tree that an earlier one removed,
    // replaced or put to sleep this step doesn't tick.
    inline void tickBehaviorTrees(ecs::ECS& ecs, const float deltaTime, std::vector<DueTree>& due) {
        due.clear();
        ecs.view<components::BehaviorTree>(ecs::exclude<components::Dormant>).each(
            [&due](const ecs::Entity entity, const components::BehaviorTree& behaviorTree) {
                // empty when made from Lua (ecs:add_behavior_tree) and never given a tree
                if (behaviorTree.BTTree) due.push_back({entity, behaviorTree.BTTree});
            });
        for (const auto& [entity, tree] : due) {
            const auto* current = ecs.tryGetComponent<components::BehaviorTree>(entity);
            if (!current || current->BTTree != tree || ecs.hasComponent<components::Dormant>(entity)) continue;
            if (const auto blackboard = current->blackboard) {
                auto context = blackboard->get<bt_nodes::BTContext>("bt_context");
                context.deltaTime = deltaTime;
                blackboard->set("bt_context", context);
            }
            tree->tickOnce();
        }
        // let go now, so a removed enemy's tree doesn't wait for the next step to go
        due.clear();
    }
}

#endif //METEORSHIP_TREETICKING_H
