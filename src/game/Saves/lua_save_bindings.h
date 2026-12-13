#ifndef METEORSHIP_LUA_SAVE_BINDINGS_H
#define METEORSHIP_LUA_SAVE_BINDINGS_H

// Lua's save file API (CUSTOM_ENTITIES.md, Unlocks): unlocks.rule and the SaveFile a rule
// and game.profile give. In a header of its own so lua_game_bindings.h stays untouched.

#include <sol/forward.hpp>

namespace ms::scripting {
    // Run by lua_game_bind.
    void lua_save_bind(sol::state& lua);
}

#endif //METEORSHIP_LUA_SAVE_BINDINGS_H
