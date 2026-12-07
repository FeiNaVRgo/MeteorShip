#ifndef METEORSHIP_LUA_PILOT_BINDINGS_H
#define METEORSHIP_LUA_PILOT_BINDINGS_H

// Lua's pilot API (CUSTOM_ENTITIES.md, Pilots), in a header of its own so adding it
// didn't touch lua_game_bindings.h, which every binding file includes.

#include <sol/forward.hpp>

#include "engine/ECS/ECS.h"

namespace ms::scripting {
    // pilots.define (Scripting/PilotRegistry.h) and what a pilot's functions get:
    // PilotStats, Abilities, AbilityContext, PilotContext. Run by lua_game_bind.
    void lua_pilot_bind(sol::state& lua);
    // ecs:get_/add_/has_/remove_pilot_stats and _abilities. Run by lua_ecs_bind.
    void lua_pilot_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType);
}

#endif //METEORSHIP_LUA_PILOT_BINDINGS_H
