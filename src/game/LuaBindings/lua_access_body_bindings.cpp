// lua_body_access_bind: see lua_component_access.h
#include "game/LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "engine/Components/Body.h"
#include "engine/Components/BoundingBox.h"
#include "engine/Components/CollisionShape.h"
#include "engine/Components/Hitbox.h"
#include "engine/Components/Immovable.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/LuaBindings/lua_component_refs.h"
#include "game/Components/Gravity.h"

namespace ms::scripting {
    void lua_body_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        engine::scripting::bind_component_access<engine::components::Rigidbody>(lua, ecsType, "rigidbody");
        engine::scripting::bind_component_access<engine::components::BoundingBox>(lua, ecsType, "bounding_box");
        engine::scripting::bind_component_access<engine::components::CollisionShape>(lua, ecsType, "collision_shape");
        engine::scripting::bind_component_access<engine::components::Hitbox>(lua, ecsType, "hitbox");
        engine::scripting::bind_component_access<engine::components::Transform>(lua, ecsType, "transform");
        engine::scripting::bind_component_access<engine::components::Body>(lua, ecsType, "body");
        engine::scripting::bind_component_access<engine::components::Immovable>(lua, ecsType, "immovable");
        engine::scripting::bind_component_access<components::GravityWell>(lua, ecsType, "gravity_well");
        engine::scripting::bind_component_access<components::Horizon>(lua, ecsType, "horizon");
        engine::scripting::bind_component_access<components::GravityLens>(lua, ecsType, "gravity_lens");
    }
}
