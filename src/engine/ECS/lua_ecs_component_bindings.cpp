// the ECS components' Lua helpers: see lua_ecs_component_bindings.h
#include "engine/ECS/lua_ecs_component_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <cstdint>

#include <sol/sol.hpp>

#include "engine/ECS/Body.h"
#include "engine/ECS/Transform.h"

namespace ms::engine::ecs {
    void lua_transform_helpers(sol::usertype<Transform>& type) {
        type[sol::base_classes] = sol::bases<sf::Transformable>();
    }

    void lua_body_helpers(sol::usertype<Body>& type) {
        type["kind"] = sol::readonly_property([](const Body& body) { return body.kind; });
        type["scale"] = sol::readonly_property([](const Body& body) { return body.scale; });
        // handed to Lua as a signed integer, bit for bit, as spawn_body's `seed` takes it back
        type["seed"] = sol::readonly_property([](const Body& body) { return static_cast<std::int64_t>(body.seed); });
        type["keep_whole"] = &Body::keepWhole;
    }
}
