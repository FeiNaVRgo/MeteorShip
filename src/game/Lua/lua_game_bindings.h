#ifndef METEORSHIP_LUA_GAME_BINDINGS_H
#define METEORSHIP_LUA_GAME_BINDINGS_H

#include <sol/forward.hpp>

namespace ms {
    class Game;
}

namespace ms::scripting {
    // Lua's game API. lua_game_bind runs the parts below in this order, then binds the
    // scenes, assets, render settings and Game, and fills the `components` and `log`
    // tables. The order matters where a part reads a global an earlier one set (the
    // `components` table picks up the usertypes, DamageAmount picks up its enum).
    void lua_game_bind(sol::state& lua, Game& game);

    // Each part has a .cpp of its own: sol2 usertypes are heavy to compile, and in one
    // file they needed more memory than the machine has. Split a part again if it grows.
    void lua_inventory_bind(sol::state& lua);        // damage types, spells, modifier hooks, turret contexts
    void lua_component_bind(sol::state& lua);        // the component usertypes and the hook contexts
    void lua_ecs_bind(sol::state& lua, Game& game);  // ECS: entities, ecs:get_/add_<component>, damage
    void lua_event_bind(sol::state& lua);            // events, the dispatcher, bus:on_<event>
    void lua_world_bind(sol::state& lua);            // the spatial index, chunks, structures, World
}

#endif // METEORSHIP_LUA_GAME_BINDINGS_H
