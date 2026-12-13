#include "game/UI/UiToolkit.h"

#include <SFML/Graphics/Image.hpp>

#include "engine/UI/Nk.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"

namespace ms::ui {
    namespace {
        // Nuklear sizes a font by its ascent-to-descent height. These are the sizes at which
        // the pixel fonts land on whole screen pixels: Silkscreen's pixel is 125 of its 1280
        // units, Jersey 10's 75 of 1500.
        constexpr float SilkscreenSize = 20.48f; // two screen pixels per font pixel
        constexpr float JerseySize = 20.f;       // one
        constexpr float BodySize = 18.f;
        constexpr float SmallSize = 16.f;
        constexpr float MonoSize = 13.f;

        // Latin-1, and the dashes, quotes, ellipsis and minus sign the fonts have
        const nk_rune GlyphRanges[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0x2212, 0x2212, 0};
    }

    void UiToolkit::addFonts(nk_font_atlas& atlas) {
        const auto add = [&](draw::Font& font, const char* file, const float size, const float cap) {
            struct nk_font_config config = nk_font_config(size);
            config.oversample_h = 1;
            config.oversample_v = 1;
            config.pixel_snap = nk_true;
            config.range = GlyphRanges;
            const auto path = engine::utility::dataPath(file).string();
            nk_font* baked = nk_font_atlas_add_from_file(&atlas, path.c_str(), size, &config);
            if (!baked) {
                // the game still runs, in Nuklear's own font
                engine::logging::error("UI font {} could not be loaded; using the built-in one", path);
                baked = nk_font_atlas_add_default(&atlas, size, nullptr);
            }
            font.cap = cap;
            baking.emplace_back(&font, baked);
        };
        // the first one added is Nuklear's default font
        add(fonts.body, "assets/fonts/PixelifySans.ttf", BodySize, 9.f);
        add(fonts.small, "assets/fonts/PixelifySans.ttf", SmallSize, 8.f);
        add(fonts.label, "assets/fonts/Silkscreen-Regular.ttf", SilkscreenSize, 10.f);
        add(fonts.labelBold, "assets/fonts/Silkscreen-Bold.ttf", SilkscreenSize, 10.f);
        add(fonts.number, "assets/fonts/Jersey10-Regular.ttf", JerseySize, 10.f);
        add(fonts.numberLarge, "assets/fonts/Jersey10-Regular.ttf", 2.f * JerseySize, 20.f);
        add(fonts.title, "assets/fonts/Jersey10-Regular.ttf", 3.f * JerseySize, 30.f);
        // Nuklear's ProggyClean: monospaced, so the console's and F1's columns line up
        struct nk_font_config mono = nk_font_config(MonoSize);
        mono.oversample_h = 1;
        mono.oversample_v = 1;
        mono.pixel_snap = nk_true;
        fonts.mono.cap = 9.f;
        baking.emplace_back(&fonts.mono, nk_font_atlas_add_default(&atlas, MonoSize, &mono));
    }

    void UiToolkit::fontsBaked() {
        // only now is the atlas baked, with each font's ascent at its size
        for (const auto& [font, baked] : baking) {
            if (!baked) continue;
            font->handle = &baked->handle;
            font->ascent = baked->info.ascent;
        }
        baking.clear();

        // the glass's dither: a 2 px checkerboard, repeated
        sf::Image tile({4, 4}, sf::Color::Transparent);
        const sf::Color dot(draw::PanelDither.r, draw::PanelDither.g, draw::PanelDither.b);
        for (unsigned y = 0; y < 4; ++y) {
            for (unsigned x = 0; x < 4; ++x) {
                if ((x < 2) != (y < 2)) tile.setPixel({x, y}, dot);
            }
        }
        if (!ditherTexture.loadFromImage(tile)) engine::logging::warn("The UI's dither texture could not be made");
        ditherTexture.setRepeated(true);
        ditherTexture.setSmooth(false);
    }

    const draw::Font& UiToolkit::font(const graph::FontId id) const {
        switch (id) {
            case graph::FontId::Body: return fonts.body;
            case graph::FontId::Small: return fonts.small;
            case graph::FontId::Label: return fonts.label;
            case graph::FontId::LabelBold: return fonts.labelBold;
            case graph::FontId::Number: return fonts.number;
            case graph::FontId::NumberLarge: return fonts.numberLarge;
            case graph::FontId::Title: return fonts.title;
            case graph::FontId::Mono: return fonts.mono;
        }
        return fonts.body;
    }

    struct nk_image UiToolkit::dither() const {
        return nk_subimage_handle(nk_handle_id(static_cast<int>(ditherTexture.getNativeHandle())), 4, 4,
                                  nk_rect(0.f, 0.f, 4.f, 4.f));
    }

    void UiToolkit::setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup) {
        pictureLookup = std::move(lookup);
        namedPictures.clear();
    }

    int UiToolkit::pictureNumber(const sf::Sprite* sprite) {
        if (!sprite) return 0;
        // the same number every time: a menu's model is written once, the HUD's every frame
        const auto [found, made] = pictureNumbers.try_emplace(sprite, static_cast<int>(screenSprites.size()) + 1);
        if (made) screenSprites.push_back(sprite);
        return found->second;
    }

    void UiToolkit::animate(const float seconds) {
        for (auto& [name, picture] : namedPictures) picture.update(seconds);
    }

    const sf::Sprite* UiToolkit::picture(const std::variant<int, std::string>& image) const {
        if (const auto* handle = std::get_if<int>(&image)) {
            return *handle >= 1 && static_cast<std::size_t>(*handle) <= screenSprites.size() ? screenSprites[static_cast<std::size_t>(*handle) - 1]
                                                                                            : nullptr;
        }
        const auto& name = std::get<std::string>(image);
        if (name.empty()) return nullptr;
        if (const auto found = namedPictures.find(name); found != namedPictures.end()) return &found->second.sprite;
        const auto* asset = pictureLookup ? pictureLookup(name) : nullptr;
        if (!asset) return nullptr;
        return &namedPictures.emplace(name, asset->createInstance()).first->second.sprite;
    }
}
