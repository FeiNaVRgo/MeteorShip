#ifndef METEORSHIP_ICE_H
#define METEORSHIP_ICE_H

// What DrawingSystem draws around things: the block of ice around what is frozen
// (Combat/Slowed.h) and the ball of a shield (Bubble, Tint.h).

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::drawing {
    // A see-through ball with that radius, clear in the middle and bright at its edge, most of all
    // at the upper left, appended to a Triangles array.
    inline void appendBubble(sf::VertexArray& triangles, const sf::Vector2f middle, const float radius, const sf::Color color) {
        constexpr std::size_t Corners = 28;
        if (!(radius > 0.f)) return;
        const auto at = [&](const std::size_t corner, const float distance) {
            const float angle = static_cast<float>(corner % Corners) / static_cast<float>(Corners) * 2.f * std::numbers::pi_v<float>;
            return middle + sf::Vector2f(std::cos(angle), std::sin(angle)) * distance;
        };
        const auto see = [&](const float alpha) { return sf::Color(color.r, color.g, color.b, static_cast<std::uint8_t>(alpha)); };
        for (std::size_t i = 0; i < Corners; ++i) {
            // clear in the middle, then a band that gets brighter, then the edge
            const float inner = radius * 0.7f, edge = radius - 2.f;
            for (const auto point : {middle, at(i, inner), at(i + 1, inner)}) triangles.append(sf::Vertex{point, see(14.f)});
            const sf::Vertex from{at(i, inner), see(14.f)}, to{at(i + 1, inner), see(14.f)};
            const sf::Vertex farFrom{at(i, edge), see(85.f)}, farTo{at(i + 1, edge), see(85.f)};
            for (const auto& vertex : {from, farFrom, farTo, from, farTo, to}) triangles.append(vertex);
            const auto outward = at(i, 1.f) - middle;
            const float lit = 0.5f - 0.35f * (outward.x + outward.y);
            const auto line = see(130.f + 120.f * lit);
            for (const auto point : {at(i, edge), at(i, radius), at(i + 1, radius), at(i, edge), at(i + 1, radius), at(i + 1, edge)}) {
                triangles.append(sf::Vertex{point, line});
            }
        }
    }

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
