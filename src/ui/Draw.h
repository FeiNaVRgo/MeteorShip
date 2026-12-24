#ifndef METEORSHIP_UI_DRAW_H
#define METEORSHIP_UI_DRAW_H

// Drawing pieces for a UI on a Nuklear command buffer (a window's canvas): stepped frames,
// bars, sprites at whole-number scales, text on whole pixels. Shapes are drawn without
// anti-aliasing, so a pixel-art look stays crisp. The colours are the caller's: the views
// take theirs from the look file (ui/Look.h, ui/Graph/Theme.h).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Color.hpp>

#include "ui/Nuklear/nuklear_config.h"

namespace sf {
    class Sprite;
}

namespace ms::ui::draw {
    inline constexpr nk_color Clear{0, 0, 0, 0};
    inline constexpr nk_color White{255, 255, 255, 255};

    [[nodiscard]] inline nk_color rgba(const sf::Color color) { return nk_color{color.r, color.g, color.b, color.a}; }
    // the colour `by` times as bright (alpha kept)
    [[nodiscard]] nk_color scaled(nk_color color, float by);
    // the colour with its alpha times `by`
    [[nodiscard]] nk_color faded(nk_color color, float by);
    // a well-mixed hash of n (for noise that is the same every frame)
    [[nodiscard]] std::uint32_t hash32(std::uint32_t n);

    // a baked font and where its letters sit in a line
    struct Font {
        const nk_user_font* handle = nullptr;
        float ascent = 0.f; // from the top of the line to the baseline
        float cap = 0.f;    // how tall a capital is

        [[nodiscard]] float width(std::string_view text) const;
        [[nodiscard]] float height() const { return handle ? handle->height : 0.f; }
    };

    // ---- shapes ----
    [[nodiscard]] struct nk_rect inset(struct nk_rect rect, float by);
    void rect(nk_command_buffer* canvas, struct nk_rect area, nk_color color);
    void outline(nk_command_buffer* canvas, struct nk_rect area, nk_color color, float thickness = 2.f);
    void dashed(nk_command_buffer* canvas, struct nk_rect area, nk_color color, float thickness = 2.f);
    // Round shapes, built from rows `pixel` tall so they stay pixel art: a filled circle, and
    // its edge only, `thickness` wide inwards from `radius`
    void disc(nk_command_buffer* canvas, float x, float y, float radius, nk_color color, float pixel = 2.f);
    void ring(nk_command_buffer* canvas, float x, float y, float radius, nk_color color, float thickness = 2.f, float pixel = 2.f);
    // `area` with its top-left and bottom-right corners cut in two steps of `step`
    void stepped(nk_command_buffer* canvas, struct nk_rect area, nk_color color, float step);
    // a stepped box: border, then the inside, dithered with `dither` (a repeating texture)
    // when there is one
    void frame(nk_command_buffer* canvas, struct nk_rect area, nk_color border, nk_color fill, float step,
               float borderWidth = 2.f, const struct nk_image* dither = nullptr);
    // a bar of short segments, lit up to `fraction`
    void ticks(nk_command_buffer* canvas, struct nk_rect area, float fraction, nk_color on, nk_color off);
    // `count` cells side by side, lit up to `fraction` (the last one partly)
    void cells(nk_command_buffer* canvas, struct nk_rect area, float fraction, int count, nk_color on, nk_color off);
    // where sprite() puts it in its box
    struct Fit {
        float most = 0.f;    // the largest scale; 0 for as big as fits
        bool bottom = false; // standing on the box's bottom edge, else in its middle
    };
    // the sprite centred in `box`, as big as fits at a whole-number scale (smaller ones
    // than the box never blur), tinted
    void sprite(nk_command_buffer* canvas, struct nk_rect box, const sf::Sprite& sprite, nk_color tint = White, Fit fit = {});
    // where sprite() draws it, and how big
    [[nodiscard]] struct nk_rect spriteRect(struct nk_rect box, const sf::Sprite& sprite, Fit fit = {});

    // ---- text ----
    enum class Align { Left, Center, Right };
    // left end at x, sitting on `baseline`; both rounded to whole pixels
    void text(nk_command_buffer* canvas, const Font& font, float x, float baseline, std::string_view text, nk_color color);
    // with a one-pixel-step outline around it in `halo` (a glow)
    void haloText(nk_command_buffer* canvas, const Font& font, float x, float baseline, std::string_view text,
                  nk_color color, nk_color halo);
    // the baseline that centres a line's capitals in `area`
    [[nodiscard]] float baselineIn(const Font& font, struct nk_rect area);
    void textIn(nk_command_buffer* canvas, const Font& font, struct nk_rect area, std::string_view text, nk_color color,
                Align align = Align::Left);
    // the text broken into lines no wider than `width`, at spaces
    [[nodiscard]] std::vector<std::string> wrap(const Font& font, std::string_view text, float width);
    // a key's or mouse button's name (engine/Input/Bindings.h) as short as it can be shown:
    // "LShift" -> "SHIFT", "Num1" -> "1", "MouseRight" -> "MOUSE R"
    [[nodiscard]] std::string keyName(std::string_view key);
    // a key's name in a small filled box ("SHIFT", "E"), its left end at x and centred on
    // centerY; returns how wide it is
    float keycap(nk_command_buffer* canvas, const Font& font, float x, float centerY, std::string_view key, nk_color fill,
                 nk_color color);
}

#endif //METEORSHIP_UI_DRAW_H
