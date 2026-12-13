#include "ui/Look.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <iterator>
#include <stdexcept>
#include <system_error>

#include <SFML/Graphics/Image.hpp>

#include "engine/Utility/DataPath.h"
#include "engine/Utility/FileIO.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"
#include "ui/Graph/Node.h"
#include "ui/Nuklear/Nk.h"

namespace ms::ui {
    namespace {
        namespace json = engine::utility::json;

        // Latin-1, when the file names no letters
        const std::vector<nk_rune> Latin1{0x0020, 0x00FF, 0};

        // the theme's roles by their name in the file
        constexpr std::pair<std::string_view, nk_color graph::Theme::*> Roles[] = {
            {"text", &graph::Theme::text},
            {"text-dim", &graph::Theme::textDim},
            {"halo", &graph::Theme::halo},
            {"accent", &graph::Theme::accent},
            {"accent-mid", &graph::Theme::accentMid},
            {"accent-deep", &graph::Theme::accentDeep},
            {"border", &graph::Theme::border},
            {"panel", &graph::Theme::panel},
            {"field", &graph::Theme::field},
            {"off", &graph::Theme::off},
            {"empty", &graph::Theme::empty},
            {"ink", &graph::Theme::ink},
            {"rule", &graph::Theme::rule},
        };

        std::string text(const boost::json::string_view view) { return {view.data(), view.size()}; }

        const json::Object& objectIn(const json::Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_object()) json::wrongType(field, "an object", where);
            return value.as_object();
        }

        // "#rrggbb" or "#rrggbbaa"
        nk_color hexColor(const json::Value& value, const std::string_view field, const std::string_view where) {
            if (value.is_string()) {
                const auto written = text(value.as_string());
                if (!written.empty() && written.front() == '#') {
                    if (const auto color = graph::parseColor(written)) return *color;
                }
            }
            json::wrongType(field, "a colour, #rrggbb or #rrggbbaa", where);
        }

        // a colour "colors" names, or #rrggbb[aa]
        nk_color colorIn(const graph::Theme& theme, const json::Value& value, const std::string_view field,
                         const std::string_view where) {
            if (value.is_string()) {
                if (const auto named = theme.find(text(value.as_string()))) return *named;
            }
            if (value.is_string() && !value.as_string().empty() && value.as_string().front() == '#') return hexColor(value, field, where);
            json::wrongType(field, "the name of a colour in \"colors\", or #rrggbb", where);
        }

        // a letter's code in hex: "00FF"
        nk_rune rune(const std::string_view code, const std::string_view where) {
            unsigned value = 0;
            const auto [end, error] = std::from_chars(code.data(), code.data() + code.size(), value, 16);
            if (error != std::errc{} || end != code.data() + code.size() || value == 0 || value > 0x10FFFFu) {
                json::fail(std::format("\"{}\" in 'glyphs' is not a letter's code in hex (00FF)", code), where);
            }
            return value;
        }

        void refuseUnknown(const json::Object& object, const std::initializer_list<std::string_view> known, const std::string_view what,
                           const std::string_view where) {
            for (const auto& [key, value] : object) {
                if (key == "_comment") continue;
                bool found = false;
                for (const auto name : known) found = found || key == json::key(name);
                if (!found) json::fail(std::format("{} has no '{}'", what, text(key)), where);
            }
        }
    }

    LookFile parseLook(const std::string_view content, const std::string_view where) {
        const auto value = json::parse(content, where);
        const auto& root = objectIn(value, "the look file", where);
        refuseUnknown(root, {"fonts", "glyphs", "colors", "roles", "dither"}, "a look file", where);
        LookFile look;

        // the colours first: the roles and the dither may name them
        if (const auto* colors = root.if_contains("colors")) {
            for (const auto& [key, color] : objectIn(*colors, "colors", where)) {
                if (key == "_comment") continue;
                const auto name = text(key);
                if (name.empty() || name.front() == '#') json::fail(std::format("'colors' can't name a colour \"{}\"", name), where);
                if (look.theme.find(name)) json::fail(std::format("'colors' names \"{}\" twice", name), where);
                look.theme.colors.emplace_back(name, hexColor(color, "colors." + name, where));
            }
        }
        if (const auto* roles = root.if_contains("roles")) {
            for (const auto& [key, color] : objectIn(*roles, "roles", where)) {
                if (key == "_comment") continue;
                const auto name = text(key);
                const auto* role = std::ranges::find_if(Roles, [&](const auto& entry) { return entry.first == name; });
                if (role == std::end(Roles)) {
                    json::fail(std::format("there is no role '{}' (text, text-dim, halo, accent, accent-mid, accent-deep, border, "
                                           "panel, field, off, empty, ink, rule)",
                                           name),
                               where);
                }
                look.theme.*(role->second) = colorIn(look.theme, color, "roles." + name, where);
            }
        }
        if (const auto* dither = root.if_contains("dither")) look.dither = colorIn(look.theme, *dither, "dither", where);

        // a font the file leaves out is its body font
        std::array<bool, graph::FontCount> given{};
        if (const auto* fonts = root.if_contains("fonts")) {
            for (const auto& [key, spec] : objectIn(*fonts, "fonts", where)) {
                if (key == "_comment") continue;
                const auto name = text(key);
                const auto id = graph::parseValue(graph::ValueType::Font, name);
                if (!id) {
                    json::fail(std::format("there is no font '{}' (body, small, label, label-bold, number, number-large, title, mono)", name),
                               where);
                }
                const auto index = static_cast<std::size_t>(std::get<int>(*id));
                const auto& object = objectIn(spec, "fonts." + name, where);
                refuseUnknown(object, {"file", "size", "cap"}, "a font", where);
                const json::Reader font(object, std::string(where));
                look.fonts[index] = {.file = font.get("file", std::string{}), .size = font.positive("size", 13.f), .cap = font.nonNegative("cap", 0.f)};
                given[index] = true;
            }
        }
        const auto body = static_cast<std::size_t>(graph::FontId::Body);
        for (std::size_t i = 0; i < graph::FontCount; ++i) {
            if (!given[i]) look.fonts[i] = look.fonts[body];
        }

        if (const auto* glyphs = root.if_contains("glyphs")) {
            if (!glyphs->is_array()) json::wrongType("glyphs", "a list of letter codes and ranges (\"0020-00FF\")", where);
            for (const auto& range : glyphs->as_array()) {
                if (!range.is_string()) json::wrongType("glyphs", "a list of letter codes and ranges (\"0020-00FF\")", where);
                const auto written = text(range.as_string());
                const auto dash = written.find('-');
                const auto first = rune(written.substr(0, dash), where);
                const auto last = dash == std::string::npos ? first : rune(written.substr(dash + 1), where);
                if (last < first) json::fail(std::format("'glyphs' range \"{}\" ends before it starts", written), where);
                look.glyphs.push_back(first);
                look.glyphs.push_back(last);
            }
            look.glyphs.push_back(0);
        }
        if (look.glyphs.size() < 3) look.glyphs = Latin1;
        return look;
    }

    LookFile readLook(const std::string_view file) {
        const auto path = engine::utility::dataPath(file);
        try {
            return parseLook(engine::utility::readTextFile(path, "the UI's look file"), path.string());
        } catch (const std::exception& error) {
            engine::logging::error("The UI is drawn plain: {}", error.what());
            LookFile plain;
            plain.glyphs = Latin1;
            return plain;
        }
    }

    Look::Look(const std::string_view file) : look(readLook(file)) { graph::setTheme(look.theme); }

    void Look::addFonts(nk_font_atlas& atlas) {
        // in FontId order, so the first, Nuklear's default, is the body font
        for (std::size_t i = 0; i < graph::FontCount; ++i) {
            const auto& spec = look.fonts[i];
            struct nk_font_config config = nk_font_config(spec.size);
            config.oversample_h = 1;
            config.oversample_v = 1;
            config.pixel_snap = nk_true;
            nk_font* baked = nullptr;
            if (spec.file.empty()) {
                // Nuklear's ProggyClean: monospaced, so the console's and F1's columns line up
                baked = nk_font_atlas_add_default(&atlas, spec.size, &config);
            } else {
                config.range = look.glyphs.data();
                const auto path = engine::utility::dataPath(spec.file).string();
                baked = nk_font_atlas_add_from_file(&atlas, path.c_str(), spec.size, &config);
                if (!baked) {
                    // the game still runs, in Nuklear's own font
                    engine::logging::error("UI font {} could not be loaded; using the built-in one", path);
                    baked = nk_font_atlas_add_default(&atlas, spec.size, nullptr);
                }
            }
            fonts[i].cap = spec.cap;
            baking.emplace_back(&fonts[i], baked);
        }
    }

    void Look::fontsBaked() {
        // only now is the atlas baked, with each font's ascent at its size
        for (const auto& [font, baked] : baking) {
            if (!baked) continue;
            font->handle = &baked->handle;
            font->ascent = baked->info.ascent;
        }
        baking.clear();

        // the glass's dither: a 2 px checkerboard, repeated
        sf::Image tile({4, 4}, sf::Color::Transparent);
        const sf::Color dot(look.dither.r, look.dither.g, look.dither.b, look.dither.a);
        for (unsigned y = 0; y < 4; ++y) {
            for (unsigned x = 0; x < 4; ++x) {
                if ((x < 2) != (y < 2)) tile.setPixel({x, y}, dot);
            }
        }
        if (!ditherTexture.loadFromImage(tile)) engine::logging::warn("The UI's dither texture could not be made");
        ditherTexture.setRepeated(true);
        ditherTexture.setSmooth(false);
    }

    nk_color Look::color(const std::string_view name) const { return look.theme.find(name).value_or(look.theme.text); }

    const draw::Font& Look::font(const graph::FontId id) const {
        const auto index = static_cast<std::size_t>(id);
        return index < fonts.size() ? fonts[index] : fonts[0];
    }

    struct nk_image Look::dither() const {
        return nk_subimage_handle(nk_handle_id(static_cast<int>(ditherTexture.getNativeHandle())), 4, 4,
                                  nk_rect(0.f, 0.f, 4.f, 4.f));
    }

    void Look::setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup) {
        pictureLookup = std::move(lookup);
        namedPictures.clear();
    }

    int Look::pictureNumber(const sf::Sprite* sprite) {
        if (!sprite) return 0;
        // the same number every time: a menu's model is written once, the HUD's every frame
        const auto [found, made] = pictureNumbers.try_emplace(sprite, static_cast<int>(screenSprites.size()) + 1);
        if (made) screenSprites.push_back(sprite);
        return found->second;
    }

    void Look::animate(const float seconds) {
        for (auto& [name, picture] : namedPictures) picture.update(seconds);
    }

    const sf::Sprite* Look::picture(const std::variant<int, std::string>& image) const {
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
