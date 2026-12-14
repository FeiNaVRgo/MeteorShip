// lua_body_access_bind: see lua_component_access.h
#include "game/Lua/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "engine/ECS/Body.h"
#include "engine/Physics/BoundingBox.h"
#include "engine/Physics/CollisionShape.h"
#include "engine/Physics/Hitbox.h"
#include "engine/Physics/Immovable.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/Scripting/lua_component_refs.h"
#include "game/World/Gravity.h"

namespace ms::lua {
    void lua_body_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        engine::scripting::bind_component_access<engine::physics::Rigidbody>(lua, ecsType, "rigidbody");
        engine::scripting::bind_component_access<engine::physics::BoundingBox>(lua, ecsType, "bounding_box");
        engine::scripting::bind_component_access<engine::physics::CollisionShape>(lua, ecsType, "collision_shape");
        engine::scripting::bind_component_access<engine::physics::Hitbox>(lua, ecsType, "hitbox");
        engine::scripting::bind_component_access<engine::ecs::Transform>(lua, ecsType, "transform");
        engine::scripting::bind_component_access<engine::ecs::Body>(lua, ecsType, "body");
        engine::scripting::bind_component_access<engine::physics::Immovable>(lua, ecsType, "immovable");
        engine::scripting::bind_component_access<world::GravityWell>(lua, ecsType, "gravity_well");
        engine::scripting::bind_component_access<world::Horizon>(lua, ecsType, "horizon");
        engine::scripting::bind_component_access<world::GravityLens>(lua, ecsType, "gravity_lens");
    }
}
