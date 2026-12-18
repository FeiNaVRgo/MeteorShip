#ifndef METEORSHIP_LUAAPIDUMP_H
#define METEORSHIP_LUAAPIDUMP_H

// Everything the bindings give a Lua state, as sorted text, one name per line: the global
// tables and what is in them, every usertype's members (its fields and properties too,
// which no script can list), and every component's Lua name, fields and methods. Two
// dumps diff cleanly, so a change to the bindings shows exactly what Lua gained or lost.
// The game writes one when METEORSHIP_LUA_API_DUMP names a file (Game.cpp).

#include <string>

#include "engine/Scripting/sol_optional_compat.h"

#include <sol/sol.hpp>

namespace ms::engine::scripting {
    [[nodiscard]] std::string describeLuaApi(sol::state_view lua);
}

#endif //METEORSHIP_LUAAPIDUMP_H
