#ifndef METEORSHIP_ROCKOUTLINE_H
#define METEORSHIP_ROCKOUTLINE_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include <SFML/System/Vector2.hpp>

namespace ms::content {
    // A lumpy closed outline around (0, 0), going round clockwise on screen: `corners`
    // points at about `radius`, pulled in by up to `roughness` (0 round, 1 very jagged)
    // and shifted a little around the circle. Only depends on its arguments, so the same
    // seed always gives the same rock.
    [[nodiscard]] inline std::vector<sf::Vector2f> rockOutline(std::uint64_t seed, const float radius, const int corners,
                                                               const float roughness) {
        // splitmix64: a small generator of its own, so drawing a rock rolls nothing else
        const auto next = [&seed] {
            seed += 0x9e3779b97f4a7c15ULL;
            std::uint64_t value = seed;
            value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
            value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
            return static_cast<float>((value ^ (value >> 31)) >> 40) / static_cast<float>(1ULL << 24); // [0, 1)
        };
        const int count = std::max(corners, 3);
        const float rough = std::clamp(roughness, 0.f, 1.f);
        const float step = 2.f * std::numbers::pi_v<float> / static_cast<float>(count);
        std::vector<sf::Vector2f> outline;
        outline.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            const float angle = (static_cast<float>(i) + (next() - 0.5f) * 0.6f) * step;
            const float distance = radius * (1.f - rough * 0.5f * next());
            outline.push_back({std::cos(angle) * distance, std::sin(angle) * distance});
        }
        return outline;
    }
}

#endif //METEORSHIP_ROCKOUTLINE_H
