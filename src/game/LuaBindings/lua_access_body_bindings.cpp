// lua_body_access_bind: see lua_component_access.h
#include "LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Hitbox.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "LuaBindings/lua_component_refs.h"

namespace ms::scripting {
    void lua_body_access_bind(sol::state& lua, sol::usertype<ecs::ECS>& ecsType) {
        using namespace components;
        bind_component_access<Rigidbody>(lua, ecsType, "rigidbody");
        bind_component_access<BoundingBox>(lua, ecsType, "bounding_box");
        bind_component_access<CollisionShape>(lua, ecsType, "collision_shape");
        bind_component_access<Hitbox>(lua, ecsType, "hitbox");
        bind_component_access<Transform>(lua, ecsType, "transform");
    }
}
