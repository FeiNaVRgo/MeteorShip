#ifndef METEORSHIP_LUA_ENEMY_WEAPONS_BINDINGS_H
#define METEORSHIP_LUA_ENEMY_WEAPONS_BINDINGS_H

// What Lua gets on EnemyWeapons beyond range and auto_fire (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::enemies {
    struct EnemyWeapons;

    // ecs:get_enemy_weapons(e): an enemy's turrets, numbered from 1 like Lua lists.
    // fire / fire_all only ask for the shot; EnemyWeaponSystem fires it later in the same
    // step. See Enemies/EnemyWeapons.h.
    MS_LUA_HELPERS void lua_enemy_weapons_helpers(sol::usertype<EnemyWeapons>& type);
}

#endif // METEORSHIP_LUA_ENEMY_WEAPONS_BINDINGS_H
