#ifndef METEORSHIP_LUA_MAP_BINDINGS_H
#define METEORSHIP_LUA_MAP_BINDINGS_H

// Lua's `run.map`, for the minimap's and the map screen's controllers (UI_SCREENS.md):
//
//   run.map.show(shown)              the map screen opened or closed
//   run.map.add({ x, y, name, color })        a waypoint; its index, or nil when there are too many
//   run.map.set(index, { name, color, x, y, shown })   changes what is given of one
//   run.map.remove(index)
//   run.map.colors                   the colours a waypoint can have
//   run.map.seen(x, y)               whether that place was in sight yet
//   run.map.draw(g, view, style)     the ground, the grid and what lies there, onto a canvas
//                                    (Screens/StarMapDrawing.h)

#include <sol/forward.hpp>

#include "game/Run/CurrentRun.h"

namespace ms::engine {
    class World;
}

namespace ms::scenes {
    // `api` is Lua's `run`; what it is given must outlive it (removeRunApi)
    void installMapApi(sol::state& lua, sol::table& api, run::CurrentRun& run, engine::World& world);
}

#endif //METEORSHIP_LUA_MAP_BINDINGS_H
