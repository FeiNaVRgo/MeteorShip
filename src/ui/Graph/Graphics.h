#ifndef METEORSHIP_GRAPH_GRAPHICS_H
#define METEORSHIP_GRAPH_GRAPHICS_H

// What a Canvas node's onDraw gets (UI_SCREENS.md, Canvas): JavaFX's GraphicsContext, in
// the pixel-holo look. Coordinates are the canvas's own (0, 0 its top-left corner); what
// falls outside it is cut off. Only good while onDraw runs.

#include <string>
#include <string_view>
#include <variant>

#include "ui/Graph/Node.h"
#include "ui/Graph/Toolkit.h"

namespace ms::ui::graph {
    struct GraphicsContext {
        nk_command_buffer* canvas = nullptr;
        const Toolkit* toolkit = nullptr;
        struct nk_rect area{}; // the canvas, in window pixels
        float opacity = 1.f;
        bool live = false;     // false once onDraw has returned

        void rect(float x, float y, float width, float height, nk_color color) const;
        // a stepped frame: border, then the fill inside it
        void frame(float x, float y, float width, float height, nk_color border, nk_color fill, float step, float thickness) const;
        void dashed(float x, float y, float width, float height, nk_color color, float thickness) const;
        // a box's edge only
        void outline(float x, float y, float width, float height, nk_color color, float thickness) const;
        void line(float x0, float y0, float x1, float y1, float thickness, nk_color color) const;
        // round shapes in rows `pixel` tall: a filled circle, and its edge only
        void disc(float x, float y, float radius, nk_color color, float pixel) const;
        void ring(float x, float y, float radius, nk_color color, float thickness, float pixel) const;
        void triangle(float x0, float y0, float x1, float y1, float x2, float y2, nk_color color) const;
        // left end at x, sitting on `baseline`
        void text(float x, float baseline, std::string_view words, FontId font, nk_color color, bool halo) const;
        [[nodiscard]] float textWidth(std::string_view words, FontId font) const;
        [[nodiscard]] float cap(FontId font) const;
        // a picture as big as fits the box at a whole-number scale (no bigger than `most`, 0 for
        // any), standing on its bottom edge if `bottom`, tinted
        void sprite(const std::variant<int, std::string>& image, float x, float y, float width, float height, nk_color tint,
                    float most, bool bottom) const;
    };
}

#endif //METEORSHIP_GRAPH_GRAPHICS_H
