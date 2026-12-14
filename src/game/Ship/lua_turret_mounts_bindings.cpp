// the TurretMountLayout's Lua helpers: see lua_turret_mounts_bindings.h
#include "game/Ship/lua_turret_mounts_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <cstddef>
#include <stdexcept>

#include <sol/sol.hpp>

#include "game/Ship/TurretMountLayout.h"

namespace ms::ship {
    void lua_turret_mount_layout_helpers(sol::usertype<TurretMountLayout>& type) {
        type["mount_count"] = [](const TurretMountLayout& value) { return value.topLeftOffsets.size(); };
        // a copy (a reference would point into the component); set_mount writes one
        type["get_mount"] = [](const TurretMountLayout& value, const std::size_t index) -> sf::Vector2f {
            if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
            return value.topLeftOffsets[index];
        };
        type["set_mount"] = [](TurretMountLayout& value, const std::size_t index, const sf::Vector2f& offset) {
            if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
            value.topLeftOffsets[index] = offset;
        };
        type["add_mount"] = [](TurretMountLayout& value, const sf::Vector2f& offset) { value.topLeftOffsets.push_back(offset); };
        type["clear"] = [](TurretMountLayout& value) { value.topLeftOffsets.clear(); };
    }
}
