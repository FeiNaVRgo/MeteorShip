// lua_actor_access_bind: see lua_component_access.h
#include "game/Lua/lua_component_access.h"

#include <optional>

#include <sol/sol.hpp>

#include "engine/Behavior/BehaviorTree.h"
#include "game/Enemies/Enemy.h"
#include "game/Enemies/EnemyWeapons.h"
#include "game/Combat/HealthBar.h"
#include "game/Ship/Player.h"
#include "engine/Scripting/lua_component_refs.h"

namespace ms::scripting {
    void lua_actor_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        using namespace components;
        engine::scripting::bind_component_access<Player>(lua, ecsType, "player");
        engine::scripting::bind_component_access<engine::components::BehaviorTree>(lua, ecsType, "behavior_tree");
        engine::scripting::bind_component_access<Enemy>(lua, ecsType, "enemy");
        engine::scripting::bind_component_access<EnemyWeapons>(lua, ecsType, "enemy_weapons");
        engine::scripting::bind_component_access<HealthBar>(lua, ecsType, "health_bar");
    }
}
