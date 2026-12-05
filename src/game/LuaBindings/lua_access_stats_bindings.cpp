// lua_stats_access_bind: see lua_component_access.h
#include "game/LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "game/Components/Damage.h"
#include "game/Components/Health.h"
#include "engine/Components/Light.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Scene.h"
#include "game/Components/TurretMountLayout.h"
#include "engine/LuaBindings/lua_component_refs.h"

namespace ms::scripting {
    void lua_stats_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        using namespace components;
        engine::scripting::bind_component_access<TurretMountLayout>(lua, ecsType, "turret_mount_layout");
        engine::scripting::bind_component_access<Projectile>(lua, ecsType, "projectile");
        engine::scripting::bind_component_access<DamageAmount>(lua, ecsType, "damage_amount");
        engine::scripting::bind_component_access<Health>(lua, ecsType, "health");
        engine::scripting::bind_component_access<engine::components::Scene>(lua, ecsType, "scene");
        engine::scripting::bind_component_access<engine::components::Light>(lua, ecsType, "light");
    }
}
