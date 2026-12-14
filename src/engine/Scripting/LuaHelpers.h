#ifndef METEORSHIP_LUAHELPERS_H
#define METEORSHIP_LUAHELPERS_H

// Marks a function that adds to a marked component's Lua type (engine/ECS/ComponentMark.h)
// what its fields alone don't give: methods, read-only views, constructors. The game's
// component registry finds every one and calls it right after the type is made. Which
// component it is for, and which of its Lua types, comes from its last parameter:
//
//   MS_LUA_HELPERS void hitboxHelpers(sol::usertype<physics::Hitbox>& type);      // the value type: hitbox:clear()
//   MS_LUA_HELPERS void drawableRefHelpers(sol::state& lua,                       // what ecs:get_drawable gives
//                                          sol::usertype<scripting::ComponentRef<graphics::Drawable>>& type);
//
// An optional first parameter, sol::state&, is for helpers that make other types too.
// Declare it in a header (that is where the registry looks for it) and define it in a
// *_bindings.cpp, so the sol code it holds compiles once. A helper for a type that isn't
// marked stops the build.

#include <sol/forward.hpp>

namespace ms::engine::scripting {
    template<typename T>
    struct ComponentRef; // engine/Scripting/lua_component_refs.h

    // the helper mark; see the top of this file
    struct LuaHelpers {};
}

#if defined(__cpp_impl_reflection)
#define MS_LUA_HELPERS [[=::ms::engine::scripting::LuaHelpers{}]]
#else
#define MS_LUA_HELPERS
#endif

#endif // METEORSHIP_LUAHELPERS_H
