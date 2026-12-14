#ifndef METEORSHIP_LUA_INVENTORY_BINDINGS_H
#define METEORSHIP_LUA_INVENTORY_BINDINGS_H

// Lua's inventory API: damage types, spells, modifier hooks, turret contexts. Run by
// lua_game_bind.

#include <sol/forward.hpp>

namespace ms::inventory {
    void lua_inventory_bind(sol::state& lua);
}

#endif //METEORSHIP_LUA_INVENTORY_BINDINGS_H
