#ifndef METEORSHIP_LUA_COMPONENT_ACCESS_H
#define METEORSHIP_LUA_COMPONENT_ACCESS_H

#include "engine/Scripting/sol_optional_compat.h"

#include "engine/ECS/ECS.h"

namespace ms::scripting {
    // ecs:get_/add_/has_/remove_<component>, and the live reference Lua gets for each
    // component (engine/Scripting/lua_component_refs.h). Each component costs a few hundred MB
    // to compile, so they are bound in groups with a .cpp each; lua_ecs_bind runs them in
    // this order. Put a new component in the smallest group, or start a new one.
    void lua_body_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType);      // rigidbody, bounding_box, collision_shape, hitbox, transform, body, immovable, gravity_well, horizon, gravity_lens
    void lua_drawable_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType);  // drawable, with its sprite and vertices
    void lua_actor_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType);     // player, behavior_tree, enemy, enemy_weapons, health_bar
    void lua_stats_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType);     // turret_mount_layout, projectile, damage_amount, health, scene, light
}

#endif // METEORSHIP_LUA_COMPONENT_ACCESS_H
