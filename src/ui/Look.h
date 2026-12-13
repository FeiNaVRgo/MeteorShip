#ifndef METEORSHIP_UI_LOOK_H
#define METEORSHIP_UI_LOOK_H

// The views' look, read from a look file (assets/screens/look.json, UI_SCREENS.md, The look):
// a font for each font name a view may use, the colours it may name and the theme's roles
// (graph::Theme), and the glass's dither colour. The look file is the only place a game puts
// these; everything here is the same for any game.
//
// A Look is also what the views are laid out and drawn with (graph::Toolkit): those fonts,
// the dither, and the pictures a view shows. The game's UI owns one; the UI editor
// (tools/ui_editor) makes its own from the same file, so its preview looks the same.
//
// Making one reads the file and gives the views its colours (graph::setTheme). Its fonts are
// baked into Nuklear's atlas: hand addFonts to NuklearUi as its font setup, then call
// fontsBaked once the NuklearUi is made, while its GL context is current (the dither is a
// texture).

#include <array>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include <SFML/Graphics/Texture.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "ui/Draw.h"
#include "ui/Graph/Theme.h"
#include "ui/Graph/Toolkit.h"

struct nk_font;
struct nk_font_atlas;

namespace sf {
    class Sprite;
}

namespace ms::ui {
    // where a game's look file is, in its data folder
    inline constexpr std::string_view DefaultLook = "assets/screens/look.json";

    // what a look file says
    struct LookFile {
        struct Font {
            std::string file;  // a .ttf in the data folder; empty for Nuklear's own (monospaced)
            float size = 13.f; // Nuklear's size: from the top of its tallest letter to the bottom of its lowest
            float cap = 0.f;   // how tall a capital is, in pixels
        };
        std::array<Font, graph::FontCount> fonts; // by graph::FontId
        // the letters baked into the atlas: first and last of each range, then 0 (Nuklear's form)
        std::vector<nk_rune> glyphs;
        graph::Theme theme;
        nk_color dither{0, 0, 0, 0}; // the glass's checkerboard
    };

    // a look file's text; throws std::runtime_error saying what is wrong, "in <where>"
    [[nodiscard]] LookFile parseLook(std::string_view content, std::string_view where);
    // the look file in the data folder; when it can't be read, logged, the plain look
    [[nodiscard]] LookFile readLook(std::string_view file = DefaultLook);

    class Look final : public graph::Toolkit {
    public:
        explicit Look(std::string_view file = DefaultLook);
        Look(const Look&) = delete;
        Look& operator=(const Look&) = delete;

        // adds the look's fonts to the atlas being built (NuklearUi's FontSetup); the first
        // ("body") is Nuklear's default
        void addFonts(nk_font_atlas& atlas);
        // once the atlas is baked: each font's handle and ascent, and the dither's texture
        void fontsBaked();

        // the colours, as the views see them
        [[nodiscard]] const graph::Theme& theme() const { return look.theme; }
        // a colour the look file names ("warn"); the theme's text colour if it names none
        [[nodiscard]] nk_color color(std::string_view name) const;

        // where an <ImageView image="name"> finds a sprite by its name (the asset manager's); each
        // one shown is animated by animate (a portrait blinks)
        void setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup);
        // a number for this picture, the same every time, for a model's <ImageView image="${n}">
        int pictureNumber(const sf::Sprite* sprite);
        // the named pictures' animations, once a frame
        void animate(float seconds);

        // graph::Toolkit
        [[nodiscard]] const draw::Font& font(graph::FontId id) const override;
        [[nodiscard]] const sf::Sprite* picture(const std::variant<int, std::string>& image) const override;
        [[nodiscard]] struct nk_image dither() const override;

    private:
        LookFile look;
        std::array<draw::Font, graph::FontCount> fonts;
        // fonts added to the atlas, finished (ascent) once it is baked
        std::vector<std::pair<draw::Font*, nk_font*>> baking;
        sf::Texture ditherTexture;
        // pictures handed to the views' models by number (pictureNumber), and the sprites found
        // by name, each animated once a frame
        std::vector<const sf::Sprite*> screenSprites;
        std::unordered_map<const sf::Sprite*, int> pictureNumbers;
        std::function<const engine::graphics::AnimatedSprite*(std::string_view)> pictureLookup;
        mutable std::map<std::string, engine::graphics::AnimatedSprite, std::less<>> namedPictures;
    };
}

#endif //METEORSHIP_UI_LOOK_H
