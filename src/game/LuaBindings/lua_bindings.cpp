#include "LuaBindings/lua_bindings.h"

#include "LuaBindings/lua_game_bindings.h"
#include "LuaBindings/lua_sfml_bindings.h"

namespace ms::scripting {
    void lua_bind(sol::state& lua, Game& game) {
        lua_sfml_bind(lua);
        lua_game_bind(lua, game);
    }
}
