#ifndef METEORSHIP_LUA_SFML_BINDINGS_H
#define METEORSHIP_LUA_SFML_BINDINGS_H

#include <sol/forward.hpp>

namespace ms::engine::scripting {
    // sf.*: vectors, rects, colors, time, shapes, textures, windows, input and SFML's events
    void lua_sfml_bind(sol::state& lua);
}

#endif // METEORSHIP_LUA_SFML_BINDINGS_H
