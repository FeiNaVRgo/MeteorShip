#ifndef METEORSHIP_LUA_STEAM_BINDINGS_H
#define METEORSHIP_LUA_STEAM_BINDINGS_H

#include <sol/forward.hpp>

namespace ms::engine::platform {
    class Steam;
}

namespace ms::scripting {
    // The `steam` table (achievements, stats, rich presence; each does nothing without
    // Steam) and `achievements.define`.
    void lua_steam_bind(sol::state& lua, engine::platform::Steam& steam);
}

#endif //METEORSHIP_LUA_STEAM_BINDINGS_H
