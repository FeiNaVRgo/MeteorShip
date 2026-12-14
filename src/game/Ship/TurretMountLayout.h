#ifndef METEORSHIP_TURRETMOUNTLAYOUT_H
#define METEORSHIP_TURRETMOUNTLAYOUT_H

#include <vector>

#include <SFML/System/Vector2.hpp>
#include "engine/ECS/ComponentMark.h"

namespace ms::ship {
    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_turret_mount_layout_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .lua = &lua_turret_mount_layout_helpers) TurretMountLayout {
        std::vector<sf::Vector2f> topLeftOffsets;
    };
}

#endif //METEORSHIP_TURRETMOUNTLAYOUT_H
