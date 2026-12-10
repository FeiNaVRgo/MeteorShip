#ifndef METEORSHIP_LUA_FINALIZERS_H
#define METEORSHIP_LUA_FINALIZERS_H

// sol2 gives every usertype's values a __gc that runs the C++ destructor, even when that
// destructor does nothing. Such a finalizer is pure cost: a value with one needs two
// collection cycles and a finalizer call before Lua frees it, and the collector's
// atomic step (which can't be split across frames) walks every value still waiting at
// once. Scripts make ~15k positions and component refs a second in a fight with 20
// enemies, which made that step take 13-44 ms (2026-12-10). Lua only finalizes a value
// whose metatable has __gc when the metatable is set, so taking the field away keeps
// new values of the type off the finalizer list.

#include <string>
#include <type_traits>

#include "engine/LuaBindings/sol_optional_compat.h"

namespace ms::engine::scripting {
    // Call right after lua.new_usertype<T>. Does nothing for a type whose destructor has
    // work to do (it owns a string, a std::function, a handle...).
    template<typename T>
    void drop_noop_finalizer(sol::state_view lua) {
        if constexpr (std::is_trivially_destructible_v<T>) {
            lua_State* L = lua.lua_state();
            // values and const values are the only kinds sol2 gives a __gc (references
            // and pointers have none, unique handles like shared_ptr need theirs)
            for (const std::string* name : {&sol::usertype_traits<T>::metatable(),
                                            &sol::usertype_traits<const T>::metatable()}) {
                if (luaL_getmetatable(L, name->c_str()) == LUA_TTABLE) {
                    lua_pushliteral(L, "__gc");
                    lua_pushnil(L);
                    lua_rawset(L, -3);
                }
                lua_pop(L, 1);
            }
        }
    }
}

#endif // METEORSHIP_LUA_FINALIZERS_H
