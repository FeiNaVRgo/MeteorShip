#ifndef METEORSHIP_TURRETMOUNTLAYOUT_H
#define METEORSHIP_TURRETMOUNTLAYOUT_H

#include <vector>

#include <SFML/System/Vector2.hpp>
#include "engine/ECS/ComponentMark.h"

namespace ms::ship {
    struct MS_COMPONENT_WITH(.fields = LuaFields::None) TurretMountLayout {
        std::vector<sf::Vector2f> topLeftOffsets;
    };
}

#endif //METEORSHIP_TURRETMOUNTLAYOUT_H
