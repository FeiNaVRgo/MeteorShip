// the EnemyWeapons' Lua helpers: see lua_enemy_weapons_bindings.h
#include "game/Enemies/lua_enemy_weapons_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <cstddef>

#include <sol/sol.hpp>

#include "game/Enemies/EnemyWeapons.h"

namespace ms::enemies {
    void lua_enemy_weapons_helpers(sol::usertype<EnemyWeapons>& type) {
        type["turret_count"] = [](const EnemyWeapons& weapons) { return weapons.turrets.size(); };
        type["is_ready"] = [](const EnemyWeapons& weapons, const int index) {
            return index >= 1 && weapons.ready(static_cast<std::size_t>(index - 1));
        };
        type["fire"] = [](EnemyWeapons& weapons, const int index, const float angle) {
            return index >= 1 && weapons.requestShot(static_cast<std::size_t>(index - 1), angle);
        };
        type["fire_all"] = [](EnemyWeapons& weapons, const float angle) { return weapons.requestAll(angle); };
    }
}
