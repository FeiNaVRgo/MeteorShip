#ifndef METEORSHIP_STARMAPDRAWING_H
#define METEORSHIP_STARMAPDRAWING_H

// Draws the part of a run's map (Run/StarMap.h) that is too much for Lua to draw piece by
// piece every frame: the explored ground, the lines between the chunks, and what was seen
// lying in space. Lua says where and in which colours (run.map.draw, scripts/lua/ui/parts/
// map_parts.lua), and draws the rest over it: the ship, enemies, landmarks, waypoints.

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Angle.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Spatial/ChunkGrid.h"
#include "ui/Nuklear/nuklear_config.h"

namespace ms::run {
    class StarMap;
}

namespace ms::ui::graph {
    struct GraphicsContext;
}

namespace ms::screens {
    // Which part of space is shown where on a canvas.
    struct MapView {
        sf::FloatRect area;       // the map's, in the canvas's pixels
        sf::Vector2f center;      // the place in space in its middle
        float scale = 0.05f;      // canvas px a world px takes
        sf::Angle turn;           // the way that is up on it, as a sprite's rotation: 0 is north
        bool round = false;       // the circle inside `area` instead of all of it
        float pixel = 2.f;        // how big the steps of a round or turned map are

        [[nodiscard]] sf::Vector2f middle() const { return area.position + area.size / 2.f; }
        [[nodiscard]] float radius() const;
        [[nodiscard]] sf::Vector2f toMap(sf::Vector2f world) const;
        [[nodiscard]] sf::Vector2f toWorld(sf::Vector2f map) const;
        // the part of space it shows, straight
        [[nodiscard]] sf::FloatRect worldBounds() const;
        // where a row of it at height `y` starts and ends; nullopt for none of it there
        [[nodiscard]] std::optional<std::pair<float, float>> rowAt(float y) const;
    };

    // how one kind of thing lying in space looks
    struct MapMarkLook {
        enum class Shape {
            Dot,     // a small square, the same size however far the map is zoomed out
            Diamond, // the same, standing on its corner
            Disc,    // as big as it is, never smaller than `least`
            Hole,    // a dark disc in a ring
        };
        Shape shape = Shape::Disc;
        nk_color color{255, 255, 255, 255};
        float least = 1.f; // px, its smallest radius
    };

    struct MapStyle {
        nk_color seen{};                                           // the explored ground
        std::vector<std::pair<std::string, nk_color>> regions;     // the ground a structure covers, by its id
        std::vector<std::pair<std::string, MapMarkLook>> marks;    // by kind; one that isn't listed isn't drawn
        std::optional<nk_color> pull;                              // the edge of a black hole's reach
        std::optional<nk_color> grid;                              // the lines between chunks...
        std::optional<nk_color> sectors;                           // ...and between sectors, drawn when those get too close
        float markSize = 1.f;                                      // times every `least`
    };

    // The ground as boxes in the view: left, top, width, height and colour. What drawStarMap
    // fills; apart so that tests can look at it.
    struct MapBox {
        float x = 0.f, y = 0.f, width = 0.f, height = 0.f;
        nk_color color{};
    };
    [[nodiscard]] std::vector<MapBox> mapGround(const run::StarMap& map, const engine::spatial::ChunkGrid& grid, const MapView& view,
                                                const MapStyle& style);

    void drawStarMap(const ui::graph::GraphicsContext& canvas, const run::StarMap& map, const engine::spatial::ChunkGrid& grid,
                     int sectorSide, const MapView& view, const MapStyle& style);
}

#endif //METEORSHIP_STARMAPDRAWING_H
