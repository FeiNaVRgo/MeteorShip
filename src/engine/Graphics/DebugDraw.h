#ifndef METEORSHIP_DEBUGDRAW_H
#define METEORSHIP_DEBUGDRAW_H

// Outlines for the F1 debug view and small shape helpers for batched drawing.

#include <cstddef>
#include <ranges>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/VertexArray.hpp>

namespace ms::engine::graphics {
    // a closed line through the points (in the states' space)
    template<std::ranges::input_range Points>
    void drawOutline(sf::RenderTarget& target, const Points& points, const sf::Color color,
                     const sf::RenderStates& states = sf::RenderStates::Default) {
        sf::VertexArray outline(sf::PrimitiveType::LineStrip);
        for (const sf::Vector2f point : points) outline.append(sf::Vertex{point, color});
        if (outline.getVertexCount() < 2) return;
        outline.append(outline[0]);
        target.draw(outline, states);
    }

    inline void drawRectOutline(sf::RenderTarget& target, const sf::FloatRect& rect, const sf::Color color,
                                const sf::RenderStates& states = sf::RenderStates::Default) {
        const auto& p = rect.position;
        const auto& s = rect.size;
        const sf::Vector2f corners[] = {p, {p.x + s.x, p.y}, p + s, {p.x, p.y + s.y}};
        drawOutline(target, corners, color, states);
    }

    // two triangles for a filled rectangle, appended to a Triangles array
    inline void appendRect(sf::VertexArray& triangles, const sf::FloatRect& rect, const sf::Color color) {
        const auto& p = rect.position;
        const auto& s = rect.size;
        const sf::Vector2f topRight{p.x + s.x, p.y};
        const sf::Vector2f bottomRight = p + s;
        const sf::Vector2f bottomLeft{p.x, p.y + s.y};
        for (const auto& corner : {p, topRight, bottomRight, p, bottomRight, bottomLeft}) {
            triangles.append(sf::Vertex{corner, color});
        }
    }

    // a frame `thickness` wide just inside the rectangle, appended to a Triangles array
    inline void appendRectBorder(sf::VertexArray& triangles, const sf::FloatRect& rect, const float thickness,
                                 const sf::Color color) {
        const auto& p = rect.position;
        const auto& s = rect.size;
        appendRect(triangles, {p, {s.x, thickness}}, color);
        appendRect(triangles, {{p.x, p.y + s.y - thickness}, {s.x, thickness}}, color);
        appendRect(triangles, {{p.x, p.y + thickness}, {thickness, s.y - 2.f * thickness}}, color);
        appendRect(triangles, {{p.x + s.x - thickness, p.y + thickness}, {thickness, s.y - 2.f * thickness}}, color);
    }
}

#endif //METEORSHIP_DEBUGDRAW_H
