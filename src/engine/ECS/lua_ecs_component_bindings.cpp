// the ECS's own components' Lua helpers (named in their marks: Transform.h, Body.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <cstdint>

#include <sol/sol.hpp>

#include "engine/ECS/Body.h"
#include "engine/ECS/Transform.h"
#include "engine/Scripting/LuaComponent.h"

namespace ms::engine::ecs {
    // everything sf.Transformable has (position, rotation, move...)
    void lua_transform_helpers(scripting::LuaComponent& type) {
        type.base<Transform, sf::Transformable>();
    }

    // made from a body kind (game/World/Bodies.h): kind, scale and seed are read-only
    void lua_body_helpers(scripting::LuaComponent& type) {
        type.property("kind", [](const Body& body) { return body.kind; });
        type.property("scale", [](const Body& body) { return body.scale; });
        // handed to Lua as a signed integer, bit for bit, as spawn_body's `seed` takes it back
        type.property("seed", [](const Body& body) { return static_cast<std::int64_t>(body.seed); });
    }
}
