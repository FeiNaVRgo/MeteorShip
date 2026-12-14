#ifndef METEORSHIP_LUA_TURRET_MOUNTS_BINDINGS_H
#define METEORSHIP_LUA_TURRET_MOUNTS_BINDINGS_H

// What Lua gets on a TurretMountLayout (engine/Scripting/LuaHelpers.h)

#include "engine/Scripting/LuaHelpers.h"

namespace ms::ship {
    struct TurretMountLayout;

    // mount_count(), get_mount(i), set_mount(i, offset), add_mount(offset), clear()
    MS_LUA_HELPERS void lua_turret_mount_layout_helpers(sol::usertype<TurretMountLayout>& type);
}

#endif // METEORSHIP_LUA_TURRET_MOUNTS_BINDINGS_H
