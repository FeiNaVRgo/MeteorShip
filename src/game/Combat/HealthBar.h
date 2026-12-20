#ifndef METEORSHIP_HEALTHBAR_H
#define METEORSHIP_HEALTHBAR_H

#include <SFML/Graphics/Color.hpp>
#include "engine/ECS/ComponentMark.h"
#include "engine/Files/JsonMarks.h"

namespace ms::combat {
    // How an entity's health bar looks (an enemy's "health_bar" in JSON, or Lua's
    // ecs:add_health_bar). Enemies without one get the defaults below; other entities
    // with Health show a bar only when they have one.
    struct MS_COMPONENT HealthBar {
        MS_JSON_HIDDEN bool visible = true;      // false ("health_bar": false): never drawn
        bool always = false;                     // also at full health (a boss)
        MS_JSON_ABOVE_ZERO float width = 26.f;   // px
        MS_JSON_ABOVE_ZERO float height = 3.f;   // px
        float above = 22.f;                      // px above the entity's centre
        MS_JSON_CLAMPED(0, 1) float lowBelow = 0.5f; // under this share of the maximum it uses lowColor
        sf::Color color{90, 210, 90};
        sf::Color lowColor{230, 90, 60};
        MS_JSON_HIDDEN sf::Color background{0, 0, 0, 160};
    };
}

#endif //METEORSHIP_HEALTHBAR_H
