#ifndef METEORSHIP_LUA_COMBAT_COMPONENT_BINDINGS_H
#define METEORSHIP_LUA_COMBAT_COMPONENT_BINDINGS_H

// What Lua gets on the combat components beyond their fields (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::combat {
    struct Projectile;
    struct DamageAmount;

    // payload, modifier hooks and the entities it hit or damaged, by index and by entity
    MS_LUA_HELPERS void lua_projectile_helpers(sol::usertype<Projectile>& type);
    // DamageAmount.DamageType: the ComponentDamageType enum (made by lua_inventory_bind)
    MS_LUA_HELPERS void lua_damage_amount_helpers(sol::state& lua, sol::usertype<DamageAmount>& type);
}

#endif // METEORSHIP_LUA_COMBAT_COMPONENT_BINDINGS_H
