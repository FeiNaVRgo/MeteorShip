#ifndef METEORSHIP_LUA_WORLD_BINDINGS_H
#define METEORSHIP_LUA_WORLD_BINDINGS_H

// Lua's world API: the spatial index, chunks, structures, bodies and World. Run by
// lua_game_bind.

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::world {
    void lua_world_bind(sol::state& lua, Game& game);
}

#endif //METEORSHIP_LUA_WORLD_BINDINGS_H
