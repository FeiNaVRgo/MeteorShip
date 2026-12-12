#include "game/LuaBindings/lua_bindings.h"

#include "game/Game.h"
#include "game/LuaBindings/lua_game_bindings.h"
#include "game/LuaBindings/lua_menu_bindings.h"
#include "game/LuaBindings/lua_settings_bindings.h"
#include "game/LuaBindings/lua_ui_bindings.h"
#include "game/LuaBindings/lua_steam_bindings.h"
#include "engine/LuaBindings/lua_image_bindings.h"
#include "engine/LuaBindings/lua_sfml_bindings.h"

namespace ms::scripting {
    void lua_bind(sol::state& lua, Game& game) {
        engine::scripting::lua_sfml_bind(lua);
        engine::scripting::lua_image_bind(lua);
        lua_game_bind(lua, game);
        lua_settings_bind(lua, game); // settings and audio, for the settings screens
        lua_ui_bind(lua);             // the views' nodes, for their controllers
        lua_menu_bind(lua, game);     // save files, pilot cards and the collection, for the menus
        lua_steam_bind(lua, game.getSteam()); // the steam table and achievements.define
    }
}
