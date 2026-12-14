#ifndef METEORSHIP_LUA_BEHAVIOR_TREE_BINDINGS_H
#define METEORSHIP_LUA_BEHAVIOR_TREE_BINDINGS_H

// What Lua gets on a BehaviorTree component (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::engine::behavior {
    struct BehaviorTree;

    // tree (a share of it, so Lua can keep it even after the component goes), blackboard,
    // has_blackboard()
    MS_LUA_HELPERS void lua_behavior_tree_helpers(sol::usertype<BehaviorTree>& type);
}

#endif // METEORSHIP_LUA_BEHAVIOR_TREE_BINDINGS_H
