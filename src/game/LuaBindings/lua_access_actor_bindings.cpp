// lua_actor_access_bind: see lua_component_access.h
#include "LuaBindings/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "Components/BehaviorTree.h"
#include "Components/Enemy.h"
#include "Components/EnemyWeapons.h"
#include "Components/HealthBar.h"
#include "Components/Player.h"
#include "LuaBindings/lua_component_refs.h"

namespace ms::scripting {
    void lua_actor_access_bind(sol::state& lua, sol::usertype<ecs::ECS>& ecsType) {
        using namespace components;
        bind_component_access<Player>(lua, ecsType, "player");
        bind_component_access<BehaviorTree>(lua, ecsType, "behavior_tree");
        bind_component_access<Enemy>(lua, ecsType, "enemy");
        bind_component_access<EnemyWeapons>(lua, ecsType, "enemy_weapons");
        bind_component_access<HealthBar>(lua, ecsType, "health_bar");
    }
}
