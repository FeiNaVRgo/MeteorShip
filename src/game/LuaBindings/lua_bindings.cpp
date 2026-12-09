#include "game/LuaBindings/lua_bindings.h"

#include "game/Game.h"
#include "game/LuaBindings/lua_game_bindings.h"
#include "game/LuaBindings/lua_steam_bindings.h"
#include "engine/LuaBindings/lua_image_bindings.h"
#include "engine/LuaBindings/lua_sfml_bindings.h"

namespace ms::scripting {
    void lua_bind(sol::state& lua, Game& game) {
        engine::scripting::lua_sfml_bind(lua);
        engine::scripting::lua_image_bind(lua);
        lua_game_bind(lua, game);
        lua_steam_bind(lua, game.getSteam()); // the steam table and achievements.define
    }
}
