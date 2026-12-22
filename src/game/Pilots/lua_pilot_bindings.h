#ifndef METEORSHIP_LUA_PILOT_BINDINGS_H
#define METEORSHIP_LUA_PILOT_BINDINGS_H

// Lua's pilot API (CUSTOM_ENTITIES.md, Pilots), in a header of its own so adding it
// didn't touch lua_game_bindings.h, which every binding file includes.

#include <sol/forward.hpp>

namespace ms::pilots {
    // pilots.define (Pilots/PilotRegistry.h) and what a pilot's functions get:
    // AbilityContext, TraitContext, Trait. Run by lua_game_bind. (PilotStats and Abilities are
    // marked components, bound with the rest.)
    void lua_pilot_bind(sol::state& lua);
}

#endif //METEORSHIP_LUA_PILOT_BINDINGS_H
