#ifndef METEORSHIP_ICE_H
#define METEORSHIP_ICE_H

// The block of ice around what is frozen (Combat/Slowed.h), drawn by DrawingSystem.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::drawing {
    // A see-through block with that radius, its facets lit from the upper left, appended to a
    // Triangles array. The same seed always makes the same block.
    inline void appendIce(sf::VertexArray& triangles, const sf::Vector2f middle, const float radius, const std::uint32_t seed) {
        constexpr std::size_t Corners = 7;
        constexpr float EdgeWidth = 2.f;
        constexpr sf::Color Edge{230, 248, 255, 225};
        std::array<sf::Vector2f, Corners> corners;
        for (std::size_t i = 0; i < Corners; ++i) {
            // each a little off, by the seed
            const auto off = static_cast<float>((seed * 2654435761u + static_cast<std::uint32_t>(i) * 40503u) >> 8 & 0xFFu) / 255.f;
            const float angle = (static_cast<float>(i) + 0.5f * off) / static_cast<float>(Corners) * 2.f * std::numbers::pi_v<float>;
            corners[i] = middle + sf::Vector2f(std::cos(angle), std::sin(angle)) * radius * (0.92f + 0.22f * off);
        }
        for (std::size_t i = 0; i < Corners; ++i) {
            const auto from = corners[i], to = corners[(i + 1) % Corners];
            const auto outward = ((from + to) / 2.f - middle).normalized();
            const float lit = 0.5f - 0.35f * (outward.x + outward.y); // 0 in the shade, 1 in the light
            const auto shade = [lit](const float dark, const float bright) { return static_cast<std::uint8_t>(dark + (bright - dark) * lit); };
            const sf::Color facet{shade(60.f, 190.f), shade(140.f, 235.f), shade(215.f, 255.f), 125};
            for (const auto point : {middle, from, to}) triangles.append(sf::Vertex{point, facet});
            const auto inside = [&](const sf::Vector2f corner) { return corner - (corner - middle).normalized() * EdgeWidth; };
            for (const auto point : {from, to, inside(to), from, inside(to), inside(from)}) triangles.append(sf::Vertex{point, Edge});
        }
    }
}

#endif //METEORSHIP_ICE_H
