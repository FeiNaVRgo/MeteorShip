#include "game/Inventory/Spell.h"

#include <numbers>
#include <vector>

namespace ms::inventory {
    std::vector<float> SpellFormation::calculateAngles(const std::size_t count, const float baseAngleRadians) const {
        if (function && count > 0) {
            if (auto custom = function(count, baseAngleRadians); custom && custom->size() == count) return *custom;
        }
        std::vector<float> angles;
        if (count == 0) return angles;
        angles.reserve(count);

        if (count == 1 || type == FormationType::None) {
            angles.push_back(baseAngleRadians);
            return angles;
        }

        constexpr float pi = std::numbers::pi_v<float>;
        // every shot i gets base + offset(i)
        const auto fill = [&](auto offset) {
            for (std::size_t i = 0; i < count; ++i) angles.push_back(baseAngleRadians + offset(i));
        };
        // the shots go round in `directions` evenly spaced directions
        const auto evenly = [&](const std::size_t directions) {
            fill([directions](const std::size_t i) {
                return static_cast<float>(i % directions) * (2.f * pi / static_cast<float>(directions));
            });
        };

        switch (type) {
            case FormationType::Behind:
                fill([](const std::size_t i) { return i == 0 ? 0.f : pi; });
                break;
            case FormationType::BiDirectional:
                evenly(2);
                break;
            case FormationType::TriDirectional:
                evenly(3);
                break;
            case FormationType::Hexagonal:
                evenly(6);
                break;
            case FormationType::AboveAndBelow:
                fill([](const std::size_t i) { return i % 2 == 0 ? pi / 2.f : -pi / 2.f; });
                break;
            case FormationType::Spread:
            case FormationType::None: {
                const float spread = spreadAngleDegrees > 0.f ? spreadAngleDegrees * pi / 180.f
                                                              : static_cast<float>(count) * 0.15f;
                const float step = spread / static_cast<float>(count - 1);
                fill([spread, step](const std::size_t i) { return -spread / 2.f + static_cast<float>(i) * step; });
                break;
            }
        }
        return angles;
    }
}
