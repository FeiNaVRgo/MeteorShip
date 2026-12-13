#ifndef METEORSHIP_UITOOLKIT_H
#define METEORSHIP_UITOOLKIT_H

// What the views are laid out and drawn with (graph::Toolkit): the UI's fonts, the glass's
// dither, and the pictures a view shows. ui::Ui owns one for the game; the UI editor
// (tools/ui_editor) makes its own, so its preview has the same fonts and pictures.
//
// Its fonts are baked into Nuklear's atlas: hand addFonts to engine::ui::NuklearUi as its
// font setup, then call fontsBaked once the NuklearUi is made, while its GL context is current
// (the dither is a texture).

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
#include "game/UI/Graph/Toolkit.h"
#include "game/UI/UiDraw.h"

struct nk_font;
struct nk_font_atlas;

namespace sf {
    class Sprite;
}

namespace ms::ui {
    class UiToolkit final : public graph::Toolkit {
    public:
        UiToolkit() = default;
        UiToolkit(const UiToolkit&) = delete;
        UiToolkit& operator=(const UiToolkit&) = delete;

        // adds the UI's fonts to the atlas being built (NuklearUi's FontSetup); the first is
        // Nuklear's default
        void addFonts(nk_font_atlas& atlas);
        // once the atlas is baked: each font's handle and ascent, and the dither's texture
        void fontsBaked();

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
        struct Fonts {
            draw::Font body;        // Pixelify Sans: sentences
            draw::Font small;       // Pixelify Sans, smaller: card text, hints
            draw::Font label;       // Silkscreen: small capitals
            draw::Font labelBold;   // Silkscreen Bold: buttons, keys
            draw::Font number;      // Jersey 10: numbers, names
            draw::Font numberLarge; // Jersey 10 at twice the size
            draw::Font title;       // Jersey 10 at three times the size
            draw::Font mono;        // Nuklear's own: console and F1 columns
        };

        Fonts fonts;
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

#endif //METEORSHIP_UITOOLKIT_H
