#ifndef METEORSHIP_LUA_IMAGE_BINDINGS_H
#define METEORSHIP_LUA_IMAGE_BINDINGS_H

#include <sol/forward.hpp>

namespace ms::engine::scripting {
    // sf.Image: a picture in memory that scripts draw pixel by pixel, for example to
    // make a sprite with game.asset_manager:add_sprite(name, image). Call after
    // lua_sfml_bind, which makes the sf table.
    void lua_image_bind(sol::state& lua);
}

#endif // METEORSHIP_LUA_IMAGE_BINDINGS_H
