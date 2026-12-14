#ifndef METEORSHIP_LUA_PHYSICS_COMPONENT_BINDINGS_H
#define METEORSHIP_LUA_PHYSICS_COMPONENT_BINDINGS_H

// What Lua gets on the physics components beyond their fields (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::engine::physics {
    struct CollisionShape;
    struct Hitbox;

    // shape:vertices(), vertex_count(), set_vertices({...}); CollisionShape.from_vertices({...})
    MS_LUA_HELPERS void lua_collision_shape_helpers(sol::usertype<CollisionShape>& type);
    // hitbox:rectangle_count(), get_rectangle(i), set_rectangle(i, r), add_rectangle(r), clear()
    MS_LUA_HELPERS void lua_hitbox_helpers(sol::usertype<Hitbox>& type);
}

#endif // METEORSHIP_LUA_PHYSICS_COMPONENT_BINDINGS_H
