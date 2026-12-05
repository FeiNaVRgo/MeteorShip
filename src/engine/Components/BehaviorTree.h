//
// Created by iformat on 10/20/26.
//

#ifndef METEORSHIP_BEHAVIORTREE_H
#define METEORSHIP_BEHAVIORTREE_H
#include <memory>

#include <behaviortree_cpp/bt_factory.h>

namespace ms::engine::components {
    struct BehaviorTree {
        // Shared, not stored in the component: a tree whose Lua spawns enemies (new trees
        // move the pool) or removes this component must finish its tick where it is.
        // BehaviorSystem holds a share while it ticks (see Systems/Behavior/TreeTicking.h).
        std::shared_ptr<BT::Tree> BTTree; //chai tea
        BT::Blackboard::Ptr blackboard;
    };
}


#endif //METEORSHIP_BEHAVIORTREE_H
