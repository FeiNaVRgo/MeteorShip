#ifndef METEORSHIP_OFFSCREENINDICATORS_H
#define METEORSHIP_OFFSCREENINDICATORS_H

// Small arrows on the edge of the window that point at things outside the view,
// so the player can see where off-screen enemies are coming from.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/PrimitiveType.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/View.hpp>

namespace ms::graphics {
    struct OffscreenIndicatorStyle {
        sf::Color color{255, 80, 60};
        float edgeInset = 14.f;     // px from the window edge to the arrow's tip
        float length = 11.f;        // px, tip to base
        float halfWidth = 6.f;      // px
        // things this far past the view's edge (world units) still count as visible,
        // so a ship that is half on screen gets no arrow
        float visibleMargin = 16.f;
        // arrows fade and shrink with distance; at this many window sizes away
        // they reach their faintest
        float fadeScreens = 2.f;
        float minAlpha = 90.f;
        float minScale = 0.6f;
    };

    // Draws one arrow for each position outside the camera's view. positions are in
    // world coordinates; the arrows are drawn in window pixels and the target's view
    // is restored afterwards.
    inline void drawOffscreenIndicators(sf::RenderTarget& target, const sf::View& camera,
                                        const std::vector<sf::Vector2f>& positions,
                                        const OffscreenIndicatorStyle& style = {}) {
        if (positions.empty()) return;
        const sf::Vector2f windowSize(target.getSize());
        const sf::Vector2f cameraSize = camera.getSize();
        if (windowSize.x <= 0.f || windowSize.y <= 0.f || cameraSize.x <= 0.f || cameraSize.y <= 0.f) return;

        const sf::Vector2f cameraHalf = cameraSize / 2.f;
        const sf::Vector2f pixelsPerUnit(windowSize.x / cameraSize.x, windowSize.y / cameraSize.y);
        const sf::Vector2f windowCenter = windowSize / 2.f;
        const sf::Vector2f tipHalf = windowCenter - sf::Vector2f(style.edgeInset, style.edgeInset);
        const float fadeDistance = style.fadeScreens * std::max(windowSize.x, windowSize.y);
        constexpr float infinity = std::numeric_limits<float>::infinity();

        sf::VertexArray arrows(sf::PrimitiveType::Triangles);
        for (const auto& position : positions) {
            const sf::Vector2f offset = position - camera.getCenter();
            if (std::abs(offset.x) <= cameraHalf.x + style.visibleMargin &&
                std::abs(offset.y) <= cameraHalf.y + style.visibleMargin) {
                continue; // on screen
            }

            // the same offset in window pixels, then shrunk until it touches the inset rect
            const sf::Vector2f pixels(offset.x * pixelsPerUnit.x, offset.y * pixelsPerUnit.y);
            const float distance = pixels.length();
            if (distance <= 0.f) continue;
            const float tx = pixels.x != 0.f ? tipHalf.x / std::abs(pixels.x) : infinity;
            const float ty = pixels.y != 0.f ? tipHalf.y / std::abs(pixels.y) : infinity;
            const float t = std::min(tx, ty);
            const sf::Vector2f tip = windowCenter + pixels * t;

            // closer enemies get bigger, brighter arrows
            const float beyondEdge = distance * (1.f - t);
            const float closeness = std::clamp(1.f - beyondEdge / fadeDistance, 0.f, 1.f);
            const float scale = style.minScale + (1.f - style.minScale) * closeness;
            sf::Color color = style.color;
            color.a = static_cast<std::uint8_t>(style.minAlpha + (255.f - style.minAlpha) * closeness);

            const sf::Vector2f direction = pixels / distance;
            const sf::Vector2f across(-direction.y, direction.x);
            const sf::Vector2f base = tip - direction * (style.length * scale);
            arrows.append(sf::Vertex{tip, color});
            arrows.append(sf::Vertex{base + across * (style.halfWidth * scale), color});
            arrows.append(sf::Vertex{base - across * (style.halfWidth * scale), color});
        }
        if (arrows.getVertexCount() == 0) return;

        const sf::View previous = target.getView();
        target.setView(sf::View(sf::FloatRect({0.f, 0.f}, windowSize)));
        target.draw(arrows);
        target.setView(previous);
    }
}

#endif //METEORSHIP_OFFSCREENINDICATORS_H
