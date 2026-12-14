// the TurretMountLayout's Lua helper (named in its mark, TurretMountLayout.h)
#include "engine/Scripting/sol_optional_compat.h"

#include <cstddef>
#include <stdexcept>

#include <sol/sol.hpp>

#include "engine/Scripting/LuaComponent.h"
#include "game/Ship/TurretMountLayout.h"

namespace ms::ship {
    // mount_count(), get_mount(i), set_mount(i, offset), add_mount(offset), clear()
    void lua_turret_mount_layout_helpers(engine::scripting::LuaComponent& type) {
        type.method("mount_count", [](const TurretMountLayout& value) { return value.topLeftOffsets.size(); });
        // a copy (a reference would point into the component); set_mount writes one
        type.method("get_mount", [](const TurretMountLayout& value, const std::size_t index) -> sf::Vector2f {
            if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
            return value.topLeftOffsets[index];
        });
        type.method("set_mount", [](TurretMountLayout& value, const std::size_t index, const sf::Vector2f& offset) {
            if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
            value.topLeftOffsets[index] = offset;
        });
        type.method("add_mount", [](TurretMountLayout& value, const sf::Vector2f& offset) { value.topLeftOffsets.push_back(offset); });
        type.method("clear", [](TurretMountLayout& value) { value.topLeftOffsets.clear(); });
    }
}
