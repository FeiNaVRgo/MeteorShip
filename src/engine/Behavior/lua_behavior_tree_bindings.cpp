// the BehaviorTree's Lua helpers: see lua_behavior_tree_bindings.h
#include "engine/Behavior/lua_behavior_tree_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <sol/sol.hpp>

#include "engine/Behavior/BehaviorTree.h"

namespace ms::engine::behavior {
    void lua_behavior_tree_helpers(sol::usertype<BehaviorTree>& type) {
        type["tree"] = sol::property([](const BehaviorTree& value) { return value.BTTree; });
        type["blackboard"] = sol::property([](BehaviorTree& value) { return value.blackboard; });
        type["has_blackboard"] = [](const BehaviorTree& value) { return static_cast<bool>(value.blackboard); };
    }
}
