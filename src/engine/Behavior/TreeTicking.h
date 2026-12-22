#ifndef METEORSHIP_TREETICKING_H
#define METEORSHIP_TREETICKING_H

#include <memory>
#include <vector>

#include "engine/Behavior/BTContext.h"
#include "engine/Behavior/BehaviorTree.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Pace.h"

namespace ms::engine::behavior {
    // a tree due to tick this step, with a share of it so it outlives its component
    struct DueTree {
        ecs::Entity entity;
        std::shared_ptr<BT::Tree> tree;
    };

    // Ticks every awake entity's behavior tree once, with deltaTime at its own pace (ECS/Pace.h)
    // in its context: the Context kept in its blackboard under ContextKey (the engine's BTContext, or the
    // game's own; see BTContext.h).
    //
    // The trees are collected in the view and ticked after it: a tree's Lua nodes may
    // spawn enemies, whose trees move the pool, or remove trees, and neither may happen
    // while a view walks the pool (ECS audit, ECS1). Each tree ticks on its own share, so
    // it runs to the end of its tick even if its Lua removes or replaces it. Trees added
    // during the step first tick on the next one; a tree that an earlier one removed,
    // replaced or put to sleep this step doesn't tick.
    template<TreeContext Context = BTContext>
    void tickBehaviorTrees(ecs::ECS& ecs, const float deltaTime, std::vector<DueTree>& due) {
        due.clear();
        ecs.view<BehaviorTree>(ecs::exclude<spatial::Dormant>).each(
            [&due](const ecs::Entity entity, const BehaviorTree& behaviorTree) {
                // empty when made from Lua (ecs:add_behavior_tree) and never given a tree
                if (behaviorTree.BTTree) due.push_back({entity, behaviorTree.BTTree});
            });
        for (const auto& [entity, tree] : due) {
            const auto* current = ecs.tryGetComponent<BehaviorTree>(entity);
            if (!current || current->BTTree != tree || ecs.hasComponent<spatial::Dormant>(entity)) continue;
            const float pace = ecs::paceOf(ecs, entity);
            if (pace <= 0.f) continue; // it stands still: it doesn't think either
            if (const auto blackboard = current->blackboard) {
                auto context = blackboard->get<Context>(ContextKey);
                context.deltaTime = deltaTime * pace;
                blackboard->set(ContextKey, context);
            }
            tree->tickOnce();
        }
        // let go now, so a removed enemy's tree doesn't wait for the next step to go
        due.clear();
    }
}

#endif //METEORSHIP_TREETICKING_H
