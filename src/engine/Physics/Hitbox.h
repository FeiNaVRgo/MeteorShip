#ifndef METEORSHIP_HITBOX_H
#define METEORSHIP_HITBOX_H

#include <array>
#include <cmath>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Angle.hpp>
#include <SFML/System/Vector2.hpp>
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::physics {
    // an oriented box: a centre, half sizes along two unit axes
    struct OBB2D {
        sf::Vector2f center;
        sf::Vector2f extents;
        sf::Vector2f axes[2];

        OBB2D(const sf::FloatRect& rectangle)
            : center(rectangle.getCenter()), extents(rectangle.size / 2.f), axes{{1.f, 0.f}, {0.f, 1.f}} {}

        OBB2D(const sf::Vector2f center, const sf::Vector2f extents, const sf::Angle angle)
            : center(center), extents(extents) {
            updateAxes(angle);
        }

        void updateAxes(const sf::Angle angle) {
            const float sinA = std::sin(angle.asRadians());
            const float cosA = std::cos(angle.asRadians());
            axes[0] = {cosA, sinA};
            axes[1] = {-sinA, cosA};
        }

        // the four corners, going round
        [[nodiscard]] std::array<sf::Vector2f, 4> corners() const {
            const auto horizontal = axes[0] * extents.x;
            const auto vertical = axes[1] * extents.y;
            return {center - horizontal - vertical, center + horizontal - vertical,
                    center + horizontal + vertical, center - horizontal + vertical};
        }
    };

    // what Lua gets beyond its fields (defined with its Lua bindings)
    void lua_hitbox_helpers(engine::scripting::LuaComponent& type);
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .lua = &lua_hitbox_helpers) Hitbox {
        std::vector<OBB2D> rectangles;
    };
}

#endif //METEORSHIP_HITBOX_H
