#include "game/Lua/lua_bindings.h"

#include "game/Game.h"
#include "game/Drawing/lua_effects_bindings.h"
#include "game/Inventory/lua_inventory_bindings.h"
#include "game/Lua/lua_game_bindings.h"
#include "game/Pilots/lua_pilot_bindings.h"
#include "game/Saves/lua_save_bindings.h"
#include "game/Saves/lua_steam_bindings.h"
#include "game/Screens/lua_menu_bindings.h"
#include "game/Screens/lua_settings_bindings.h"
#include "game/World/lua_world_bindings.h"
#include "engine/Scripting/lua_event_bindings.h"
#include "engine/Scripting/lua_image_bindings.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "ui/Lua/lua_ui_bindings.h"

namespace ms::lua {
    // Every binder, in order: a later one may use the types an earlier one made (a hook
    // context's World, a component field's sf.Vector2f).
    void lua_bind(sol::state& lua, Game& game) {
        engine::scripting::lua_sfml_bind(lua);       // sf.* value types, keys and mouse, the window
        engine::scripting::lua_image_bind(lua);      // sf.Image, for sprites drawn by scripts
        engine::scripting::lua_event_bind(lua);      // the event bus: on_<event>(fn) for every marked event
        game.getLuaLayers().bind(lua);               // input: layers scripts add, held keys
        drawing::lua_effects_bind(lua, game);        // Light, LightFade and the effects table
        inventory::lua_inventory_bind(lua);          // spells, turrets, their enums and hook contexts
        lua_component_bind(lua);                     // enemy, pickup, damage and ship hook contexts; BT handles
        lua_ecs_bind(lua, game);                     // the ECS and every marked component
        world::lua_world_bind(lua, game);            // the World, chunks, spatial index, body kinds
        pilots::lua_pilot_bind(lua);                 // pilots.define and what a pilot's functions get
        saves::lua_save_bind(lua);                   // unlocks.rule and SaveFile
        lua_game_bind(lua, game);                    // the Game, scenes, assets, render settings, log
        screens::lua_settings_bind(lua, game);       // settings, controls and audio, for the settings screen
        ui::lua::lua_ui_bind(lua);                   // the views' nodes, for their controllers
        screens::lua_menu_bind(lua, game);           // save files, pilot cards and the collection
        saves::lua_steam_bind(lua, game.getSteam()); // the steam table and achievements.define
    }
}
