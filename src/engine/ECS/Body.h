#ifndef METEORSHIP_BODY_H
#define METEORSHIP_BODY_H

#include <cstdint>
#include <string>
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::ecs {
    // Made from a body kind, one that a Lua script defined with bodies.define (a rock, a
    // black hole...; CUSTOM_ENTITIES.md, Bodies). The kind's make function put its other
    // components together; these are what it needs to make the same body again.
    struct MS_COMPONENT_WITH(.fields = LuaFields::None) Body {
        std::string kind;
        float scale = 1.f;
        std::uint64_t seed = 0; // make ran with the random stream seeded from this
        // saved with its chunk as it is, every component, instead of as a recipe that
        // makes it again from its kind (scale, seed, where it was, how it moved, health)
        bool keepWhole = false;
    };
}

#endif //METEORSHIP_BODY_H
