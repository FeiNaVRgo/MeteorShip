//
// Created by iformat on 10/20/26.
//

#ifndef METEORSHIP_BEHAVIORTREE_H
#define METEORSHIP_BEHAVIORTREE_H
#include <memory>

#include <behaviortree_cpp/bt_factory.h>
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::behavior {
    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_behavior_tree_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .lua = &lua_behavior_tree_helpers) BehaviorTree {
        // Shared, not stored in the component: a tree whose Lua spawns enemies (new trees
        // move the pool) or removes this component must finish its tick where it is.
        // BehaviorSystem holds a share while it ticks (see Behavior/TreeTicking.h).
        std::shared_ptr<BT::Tree> BTTree; //chai tea
        BT::Blackboard::Ptr blackboard;
    };
}


#endif //METEORSHIP_BEHAVIORTREE_H
