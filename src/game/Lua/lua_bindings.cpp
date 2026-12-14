#include "game/Lua/lua_bindings.h"

#include "game/Game.h"
#include "game/Lua/lua_game_bindings.h"
#include "game/Screens/lua_menu_bindings.h"
#include "game/Screens/lua_settings_bindings.h"
#include "game/Saves/lua_steam_bindings.h"
#include "engine/Scripting/lua_image_bindings.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "ui/Lua/lua_ui_bindings.h"

namespace ms::lua {
    void lua_bind(sol::state& lua, Game& game) {
        engine::scripting::lua_sfml_bind(lua);
        engine::scripting::lua_image_bind(lua);
        lua_game_bind(lua, game);
        screens::lua_settings_bind(lua, game); // settings and audio, for the settings screens
        ui::lua::lua_ui_bind(lua); // the views' nodes, for their controllers
        screens::lua_menu_bind(lua, game);     // save files, pilot cards and the collection, for the menus
        saves::lua_steam_bind(lua, game.getSteam()); // the steam table and achievements.define
    }
}
