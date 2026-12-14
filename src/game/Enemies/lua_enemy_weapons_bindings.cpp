// the EnemyWeapons' Lua helper (named in its mark, EnemyWeapons.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <cstddef>

#include <sol/sol.hpp>

#include "engine/Scripting/LuaComponent.h"
#include "game/Enemies/EnemyWeapons.h"

namespace ms::enemies {
    // ecs:get_enemy_weapons(e): an enemy's turrets, numbered from 1 like Lua lists.
    // fire / fire_all only ask for the shot; EnemyWeaponSystem fires it later in the same
    // step. See Enemies/EnemyWeapons.h.
    void lua_enemy_weapons_helpers(engine::scripting::LuaComponent& type) {
        type.method("turret_count", [](const EnemyWeapons& weapons) { return weapons.turrets.size(); });
        type.method("is_ready", [](const EnemyWeapons& weapons, const int index) {
            return index >= 1 && weapons.ready(static_cast<std::size_t>(index - 1));
        });
        type.method("fire", [](EnemyWeapons& weapons, const int index, const float angle) {
            return index >= 1 && weapons.requestShot(static_cast<std::size_t>(index - 1), angle);
        });
        type.method("fire_all", [](EnemyWeapons& weapons, const float angle) { return weapons.requestAll(angle); });
    }
}
