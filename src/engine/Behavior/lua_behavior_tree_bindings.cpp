// the BehaviorTree's Lua helper (named in its mark, BehaviorTree.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <sol/sol.hpp>

#include "engine/Behavior/BehaviorTree.h"
#include "engine/Scripting/LuaComponent.h"

namespace ms::engine::behavior {
    // tree (a share of it, so Lua can keep it even after the component goes), blackboard,
    // has_blackboard()
    void lua_behavior_tree_helpers(scripting::LuaComponent& type) {
        type.property("tree", [](const BehaviorTree& value) { return value.BTTree; });
        type.property("blackboard", [](const BehaviorTree& value) { return value.blackboard; });
        type.method("has_blackboard", [](const BehaviorTree& value) { return static_cast<bool>(value.blackboard); });
    }
}
