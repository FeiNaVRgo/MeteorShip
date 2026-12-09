#ifndef METEORSHIP_UIDRAW_H
#define METEORSHIP_UIDRAW_H

// Ui's palette and drawing pieces, on a Nuklear command buffer (a window's canvas). Only
// ui::Ui's own files use these; everything else goes through Ui.
//
// The look is "pixel holo": dark dithered glass, frames with their top-left and
// bottom-right corners cut in steps, cyan for what the player can act on, pixel fonts.
// Shapes are drawn without anti-aliasing and text on whole pixels, so it stays crisp.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Color.hpp>

#include "engine/nuklear_config.h"

namespace sf {
    class Sprite;
}

namespace ms::ui::draw {
    // ---- palette ----
    inline constexpr nk_color Background{3, 6, 10, 255};
    inline constexpr nk_color PanelFill{5, 15, 21, 255};
    inline constexpr nk_color PanelDither{10, 31, 41, 255};
    inline constexpr nk_color PanelBorder{29, 93, 112, 255};
    inline constexpr nk_color SlotFill{7, 18, 22, 255};
    inline constexpr nk_color SlotBorder{42, 88, 102, 255};
    inline constexpr nk_color SlotEmpty{29, 63, 74, 255};
    inline constexpr nk_color Rule{19, 48, 58, 255};
    inline constexpr nk_color Cyan{127, 243, 255, 255};
    inline constexpr nk_color CyanMid{63, 184, 208, 255};
    inline constexpr nk_color CyanDeep{13, 42, 53, 255};
    inline constexpr nk_color Halo{19, 70, 86, 255};
    inline constexpr nk_color Ink{3, 32, 42, 255}; // text on cyan
    inline constexpr nk_color Text{230, 246, 250, 255};
    inline constexpr nk_color TextDim{169, 196, 204, 255};
    inline constexpr nk_color Label{111, 154, 166, 255};
    inline constexpr nk_color BarOff{15, 52, 66, 255};
    inline constexpr nk_color HullOff{16, 38, 46, 255};
    inline constexpr nk_color Better{111, 220, 127, 255};
    inline constexpr nk_color Worse{255, 95, 122, 255};
    inline constexpr nk_color Warn{255, 179, 71, 255};
    inline constexpr nk_color Dim{2, 4, 8, 150};       // over the game behind a panel
    inline constexpr nk_color Backing{3, 6, 10, 150};  // behind HUD text over the game
    inline constexpr nk_color Clear{0, 0, 0, 0};
    inline constexpr nk_color White{255, 255, 255, 255};

    [[nodiscard]] inline nk_color rgba(const sf::Color color) { return nk_color{color.r, color.g, color.b, color.a}; }
    // the colour `by` times as bright (alpha kept)
    [[nodiscard]] nk_color scaled(nk_color color, float by);
    // the colour with its alpha times `by`
    [[nodiscard]] nk_color faded(nk_color color, float by);
    // a well-mixed hash of n (for noise that is the same every frame)
    [[nodiscard]] std::uint32_t hash32(std::uint32_t n);
    // a file number from 1000 to 9999, the same every time for the same id (pilots, save files)
    [[nodiscard]] std::uint32_t fileNumber(std::string_view id);

    // what a spell is, by its card's kind ("Projectile", "Modifier"...): its slot's colours
    enum class Kind { Projectile, Modifier, Multicast, Trigger, Utility, Turret };
    struct KindColors {
        nk_color line;
        nk_color fill;
    };
    [[nodiscard]] Kind kindOf(std::string_view cardKind);
    [[nodiscard]] KindColors colorsOf(Kind kind);
    [[nodiscard]] const char* nameOf(Kind kind); // "PROJECTILE"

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
    // with a one-pixel-step outline around it (the "glow" of the look)
    void haloText(nk_command_buffer* canvas, const Font& font, float x, float baseline, std::string_view text,
                  nk_color color, nk_color halo = Halo);
    // the baseline that centres a line's capitals in `area`
    [[nodiscard]] float baselineIn(const Font& font, struct nk_rect area);
    void textIn(nk_command_buffer* canvas, const Font& font, struct nk_rect area, std::string_view text, nk_color color,
                Align align = Align::Left);
    // the text broken into lines no wider than `width`, at spaces
    [[nodiscard]] std::vector<std::string> wrap(const Font& font, std::string_view text, float width);
    // a key's name as short as it can be shown: "LShift" -> "SHIFT"
    [[nodiscard]] std::string keyName(std::string_view key);
    // a key's name in a small filled box ("SHIFT", "E"), its left end at x and centred on
    // centerY; returns how wide it is
    float keycap(nk_command_buffer* canvas, const Font& font, float x, float centerY, std::string_view key, nk_color fill,
                 nk_color color);
}

#endif //METEORSHIP_UIDRAW_H
