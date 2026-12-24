#include "ui/Graph/Graphics.h"

#include "ui/Draw.h"
#include "ui/Graph/Theme.h"

namespace ms::ui::graph {
    namespace {
        nk_color fade(const nk_color color, const float opacity) { return opacity >= 1.f ? color : draw::faded(color, opacity); }
    }

    void GraphicsContext::rect(const float x, const float y, const float width, const float height, const nk_color color) const {
        if (!live) return;
        draw::rect(canvas, nk_rect(area.x + x, area.y + y, width, height), fade(color, opacity));
    }

    void GraphicsContext::frame(const float x, const float y, const float width, const float height, const nk_color border,
                                const nk_color fill, const float step, const float thickness) const {
        if (!live) return;
        draw::frame(canvas, nk_rect(area.x + x, area.y + y, width, height), fade(border, opacity), fade(fill, opacity), step, thickness);
    }

    void GraphicsContext::dashed(const float x, const float y, const float width, const float height, const nk_color color,
                                 const float thickness) const {
        if (!live) return;
        draw::dashed(canvas, nk_rect(area.x + x, area.y + y, width, height), fade(color, opacity), thickness);
    }

    void GraphicsContext::text(const float x, const float baseline, const std::string_view words, const FontId font, const nk_color color,
                               const bool halo) const {
        if (!live) return;
        const auto& face = toolkit->font(font);
        if (halo) draw::haloText(canvas, face, area.x + x, area.y + baseline, words, fade(color, opacity), fade(theme().halo, opacity));
        else draw::text(canvas, face, area.x + x, area.y + baseline, words, fade(color, opacity));
    }

    float GraphicsContext::textWidth(const std::string_view words, const FontId font) const { return toolkit->font(font).width(words); }

    float GraphicsContext::cap(const FontId font) const { return toolkit->font(font).cap; }

    void GraphicsContext::outline(const float x, const float y, const float width, const float height, const nk_color color,
                                  const float thickness) const {
        draw::outline(canvas, nk_rect(area.x + x, area.y + y, width, height), fade(color, opacity), thickness);
    }

    void GraphicsContext::line(const float x0, const float y0, const float x1, const float y1, const float thickness,
                               const nk_color color) const {
        nk_stroke_line(canvas, area.x + x0, area.y + y0, area.x + x1, area.y + y1, thickness, fade(color, opacity));
    }

    void GraphicsContext::disc(const float x, const float y, const float radius, const nk_color color, const float pixel) const {
        if (!live) return;
        draw::disc(canvas, area.x + x, area.y + y, radius, fade(color, opacity), pixel);
    }

    void GraphicsContext::ring(const float x, const float y, const float radius, const nk_color color, const float thickness,
                               const float pixel) const {
        if (!live) return;
        draw::ring(canvas, area.x + x, area.y + y, radius, fade(color, opacity), thickness, pixel);
    }

    void GraphicsContext::triangle(const float x0, const float y0, const float x1, const float y1, const float x2, const float y2,
                                   const nk_color color) const {
        if (!live) return;
        nk_fill_triangle(canvas, area.x + x0, area.y + y0, area.x + x1, area.y + y1, area.x + x2, area.y + y2, fade(color, opacity));
    }

    void GraphicsContext::sprite(const std::variant<int, std::string>& image, const float x, const float y, const float width,
                                 const float height, const nk_color tint, const float most, const bool bottom) const {
        if (!live) return;
        if (const auto* picture = toolkit->picture(image)) {
            draw::sprite(canvas, nk_rect(area.x + x, area.y + y, width, height), *picture, fade(tint, opacity), {.most = most, .bottom = bottom});
        }
    }
}
