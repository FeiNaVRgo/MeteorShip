// lua_stats_access_bind: see lua_component_access.h
#include "LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "Components/Damage.h"
#include "Components/Health.h"
#include "Components/Light.h"
#include "Components/Projectile.h"
#include "Components/Scene.h"
#include "Components/TurretMountLayout.h"
#include "LuaBindings/lua_component_refs.h"

namespace ms::scripting {
    void lua_stats_access_bind(sol::state& lua, sol::usertype<ecs::ECS>& ecsType) {
        using namespace components;
        bind_component_access<TurretMountLayout>(lua, ecsType, "turret_mount_layout");
        bind_component_access<Projectile>(lua, ecsType, "projectile");
        bind_component_access<DamageAmount>(lua, ecsType, "damage_amount");
        bind_component_access<Health>(lua, ecsType, "health");
        bind_component_access<Scene>(lua, ecsType, "scene");
        bind_component_access<Light>(lua, ecsType, "light");
    }
}
