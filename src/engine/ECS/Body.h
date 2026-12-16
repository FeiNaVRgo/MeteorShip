#ifndef METEORSHIP_BODY_H
#define METEORSHIP_BODY_H

#include <cstdint>
#include <string>
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::ecs {
    // Made from a body kind, one that a Lua script defined with bodies.define (a rock, a
    // black hole...; CUSTOM_ENTITIES.md, Bodies). The kind's make function put its other
    // components together; these are what it needs to make the same body again.
    // kind, scale and seed, read-only (defined with its Lua bindings)
    void lua_body_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.lua = &lua_body_helpers) Body {
        MS_LUA_HIDDEN std::string kind;
        MS_LUA_HIDDEN float scale = 1.f;
        MS_LUA_HIDDEN std::uint64_t seed = 0; // make ran with the random stream seeded from this
        // stored whole with its chunk (every component) when the chunk unloads, instead of
        // as a recipe that makes it again from its kind (scale, seed, where it was, how it
        // moved, health). Lua: keep_whole
        bool keepWhole = false;
    };
}

#endif //METEORSHIP_BODY_H
