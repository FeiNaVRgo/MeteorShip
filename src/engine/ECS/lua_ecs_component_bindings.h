#ifndef METEORSHIP_LUA_ECS_COMPONENT_BINDINGS_H
#define METEORSHIP_LUA_ECS_COMPONENT_BINDINGS_H

// What Lua gets on the ECS's own components beyond their fields (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::engine::ecs {
    struct Transform;
    struct Body;

    // everything sf.Transformable has (position, rotation, move...)
    MS_LUA_HELPERS void lua_transform_helpers(sol::usertype<Transform>& type);
    // made from a body kind (game/World/Bodies.h): kind, scale and seed read-only, keep_whole
    MS_LUA_HELPERS void lua_body_helpers(sol::usertype<Body>& type);
}

#endif // METEORSHIP_LUA_ECS_COMPONENT_BINDINGS_H
