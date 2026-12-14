#ifndef METEORSHIP_LUA_DRAWABLE_BINDINGS_H
#define METEORSHIP_LUA_DRAWABLE_BINDINGS_H

// What Lua gets on a Drawable beyond its fields (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::engine::graphics {
    struct Drawable;

    // has_vertices/texture/sprite, vertices(), set_vertices, set_texture_from_file,
    // set_sprite, sprite()
    MS_LUA_HELPERS void lua_drawable_helpers(sol::usertype<Drawable>& type);
    // ecs:get_drawable(e):sprite() / :vertices(): the live sprite and vertex array (nil
    // when it has none), found again on every use, so they are safe to keep (ECS6)
    MS_LUA_HELPERS void lua_drawable_reference_helpers(sol::state& lua, sol::usertype<scripting::ComponentRef<Drawable>>& type);
}

#endif // METEORSHIP_LUA_DRAWABLE_BINDINGS_H
