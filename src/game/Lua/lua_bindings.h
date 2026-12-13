//
// Created by iformat on 11/17/26.
//

#ifndef METEORSHIP_LUA_BINDINGS_H
#define METEORSHIP_LUA_BINDINGS_H

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::scripting {
    // everything Lua can reach: sf.* from the engine, then the game's API (lua_game_bindings.h)
    void lua_bind(sol::state& lua, Game& game);
}

#endif //METEORSHIP_LUA_BINDINGS_H
