#include "ui/Draw.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <utility>

#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>

#include "ui/Nuklear/Nk.h"

namespace ms::ui::draw {
    nk_color scaled(const nk_color color, const float by) {
        const auto channel = [by](const nk_byte value) {
            return static_cast<nk_byte>(std::clamp(std::lround(static_cast<float>(value) * by), 0L, 255L));
        };
        return nk_color{channel(color.r), channel(color.g), channel(color.b), color.a};
    }

    nk_color faded(const nk_color color, const float by) {
        return nk_color{color.r, color.g, color.b,
                        static_cast<nk_byte>(std::clamp(std::lround(static_cast<float>(color.a) * by), 0L, 255L))};
    }

    std::uint32_t hash32(std::uint32_t n) {
        n ^= n >> 16;
        n *= 0x7feb352dU;
        n ^= n >> 15;
        n *= 0x846ca68bU;
        n ^= n >> 16;
        return n;
    }

    float Font::width(const std::string_view text) const {
        if (!handle || text.empty()) return 0.f;
        return handle->width(handle->userdata, handle->height, text.data(), static_cast<int>(text.size()));
    }

    struct nk_rect inset(const struct nk_rect rect, const float by) {
        return nk_rect(rect.x + by, rect.y + by, std::max(0.f, rect.w - 2.f * by), std::max(0.f, rect.h - 2.f * by));
    }

    void rect(nk_command_buffer* canvas, const struct nk_rect area, const nk_color color) {
        if (area.w <= 0.f || area.h <= 0.f || color.a == 0) return;
        nk_fill_rect(canvas, area, 0.f, color);
    }

    void outline(nk_command_buffer* canvas, const struct nk_rect area, const nk_color color, const float thickness) {
        rect(canvas, nk_rect(area.x, area.y, area.w, thickness), color);
        rect(canvas, nk_rect(area.x, area.y + area.h - thickness, area.w, thickness), color);
        rect(canvas, nk_rect(area.x, area.y + thickness, thickness, area.h - 2.f * thickness), color);
        rect(canvas, nk_rect(area.x + area.w - thickness, area.y + thickness, thickness, area.h - 2.f * thickness), color);
    }

    void dashed(nk_command_buffer* canvas, const struct nk_rect area, const nk_color color, const float thickness) {
        const float dash = 2.f * thickness;
        for (float x = area.x; x < area.x + area.w; x += 2.f * dash) {
            const float length = std::min(dash, area.x + area.w - x);
            rect(canvas, nk_rect(x, area.y, length, thickness), color);
            rect(canvas, nk_rect(x, area.y + area.h - thickness, length, thickness), color);
        }
        for (float y = area.y; y < area.y + area.h; y += 2.f * dash) {
            const float length = std::min(dash, area.y + area.h - y);
            rect(canvas, nk_rect(area.x, y, thickness, length), color);
            rect(canvas, nk_rect(area.x + area.w - thickness, y, thickness, length), color);
        }
    }

    namespace {
        // A circle's rows, top to bottom, those as wide as each other as one:
        // row(top, height, half) with half its width, in whole pixels of that size. `edge` is
        // how far in from the radius the rows are measured too, for a ring: row(..., half, hole),
        // `hole` half the width of what is left open in the middle.
        template<typename F>
        void forEachRow(const float radius, const float edge, const float pixel, F&& row) {
            if (radius <= 0.f || pixel <= 0.f) return;
            const auto halfAt = [pixel](const float r, const float height) {
                const float square = r * r - height * height;
                return r > 0.f && square > 0.f ? std::round(std::sqrt(square) / pixel) * pixel : 0.f;
            };
            const float reach = std::ceil(radius / pixel) * pixel;
            float top = -reach, half = -1.f, hole = -1.f;
            for (float y = -reach; y < reach; y += pixel) {
                const float middle = y + pixel / 2.f;
                const float wide = halfAt(radius, middle), open = halfAt(radius - edge, middle);
                if (wide == half && open == hole) continue;
                if (half > 0.f) row(top, y - top, half, hole);
                top = y;
                half = wide;
                hole = open;
            }
            if (half > 0.f) row(top, reach - top, half, hole);
        }
    }

    void disc(nk_command_buffer* canvas, const float x, const float y, const float radius, const nk_color color, const float pixel) {
        forEachRow(radius, radius, pixel, [&](const float top, const float height, const float half, float) {
            rect(canvas, nk_rect(x - half, y + top, 2.f * half, height), color);
        });
    }

    void ring(nk_command_buffer* canvas, const float x, const float y, const float radius, const nk_color color, const float thickness,
              const float pixel) {
        forEachRow(radius, thickness, pixel, [&](const float top, const float height, const float half, const float hole) {
            if (hole <= 0.f) {
                rect(canvas, nk_rect(x - half, y + top, 2.f * half, height), color);
                return;
            }
            rect(canvas, nk_rect(x - half, y + top, half - hole, height), color);
            rect(canvas, nk_rect(x + hole, y + top, half - hole, height), color);
        });
    }

    namespace {
        // the stepped box as five bands, top to bottom (Nuklear only fills convex shapes)
        template<typename F>
        void forEachBand(const struct nk_rect area, const float step, F&& band) {
            const float notch = 2.f * step;
            if (step <= 0.f || area.h < 2.f * notch || area.w < notch) {
                band(area);
                return;
            }
            const float x = area.x, y = area.y, w = area.w, h = area.h;
            band(nk_rect(x + notch, y, w - notch, step));
            band(nk_rect(x + step, y + step, w - step, step));
            band(nk_rect(x, y + notch, w, h - 2.f * notch));
            band(nk_rect(x, y + h - notch, w - step, step));
            band(nk_rect(x, y + h - step, w - notch, step));
        }
    }

    void stepped(nk_command_buffer* canvas, const struct nk_rect area, const nk_color color, const float step) {
        forEachBand(area, step, [&](const struct nk_rect band) { rect(canvas, band, color); });
    }

    void frame(nk_command_buffer* canvas, const struct nk_rect area, const nk_color border, const nk_color fill,
               const float step, const float borderWidth, const struct nk_image* dither) {
        if (borderWidth > 0.f) stepped(canvas, area, border, step);
        const auto inside = inset(area, borderWidth);
        stepped(canvas, inside, fill, step);
        if (!dither) return;
        forEachBand(inside, step, [&](const struct nk_rect band) {
            if (band.w <= 0.f || band.h <= 0.f) return;
            // the pattern is laid on the screen, so neighbouring bands line up
            struct nk_image tile = *dither;
            tile.region[0] = static_cast<nk_ushort>(std::max(0.f, band.x));
            tile.region[1] = static_cast<nk_ushort>(std::max(0.f, band.y));
            tile.region[2] = static_cast<nk_ushort>(band.w);
            tile.region[3] = static_cast<nk_ushort>(band.h);
            nk_draw_image(canvas, band, &tile, White);
        });
    }

    void ticks(nk_command_buffer* canvas, const struct nk_rect area, const float fraction, const nk_color on,
               const nk_color off) {
        constexpr float Segment = 4.f;
        constexpr float Pitch = 6.f;
        const float lit = area.x + area.w * std::clamp(fraction, 0.f, 1.f);
        for (float x = area.x; x < area.x + area.w; x += Pitch) {
            const float width = std::min(Segment, area.x + area.w - x);
            rect(canvas, nk_rect(x, area.y, width, area.h), x < lit ? on : off);
        }
    }

    void cells(nk_command_buffer* canvas, const struct nk_rect area, const float fraction, const int count,
               const nk_color on, const nk_color off) {
        if (count <= 0) return;
        constexpr float Gap = 3.f;
        const float width = std::floor((area.w - Gap * static_cast<float>(count - 1)) / static_cast<float>(count));
        const float filled = std::clamp(fraction, 0.f, 1.f) * static_cast<float>(count);
        for (int i = 0; i < count; ++i) {
            const auto cell = nk_rect(area.x + static_cast<float>(i) * (width + Gap), area.y, width, area.h);
            stepped(canvas, cell, off, 1.f);
            const float part = std::clamp(filled - static_cast<float>(i), 0.f, 1.f);
            if (part >= 1.f) stepped(canvas, cell, on, 1.f);
            else if (part > 0.f) rect(canvas, nk_rect(cell.x, cell.y, std::max(1.f, std::round(cell.w * part)), cell.h), on);
        }
    }

    struct nk_rect spriteRect(const struct nk_rect box, const sf::Sprite& sprite, const Fit fit) {
        const auto source = sprite.getTextureRect();
        const float width = static_cast<float>(std::abs(source.size.x));
        const float height = static_cast<float>(std::abs(source.size.y));
        if (width <= 0.f || height <= 0.f) return nk_rect(box.x, box.y, 0.f, 0.f);
        const float room = std::min(box.w / width, box.h / height);
        // a whole-number scale keeps every pixel the same size; only a sprite bigger than
        // the box is shrunk by a fraction
        float scale = room >= 1.f ? std::floor(room) : room;
        if (fit.most > 0.f) scale = std::min(scale, fit.most);
        const float w = std::round(width * scale);
        const float h = std::round(height * scale);
        const float y = fit.bottom ? box.y + box.h - h : box.y + (box.h - h) / 2.f;
        return nk_rect(std::round(box.x + (box.w - w) / 2.f), std::round(y), w, h);
    }

    void sprite(nk_command_buffer* canvas, const struct nk_rect box, const sf::Sprite& sprite, const nk_color tint,
                const Fit fit) {
        const auto place = spriteRect(box, sprite, fit);
        if (place.w <= 0.f || place.h <= 0.f) return;
        const auto image = nuklear::subImage(sprite);
        nk_draw_image(canvas, place, &image, tint);
    }

    void text(nk_command_buffer* canvas, const Font& font, const float x, const float baseline, const std::string_view text,
              const nk_color color) {
        if (!font.handle || text.empty()) return;
        // +1 so Nuklear never clips the last letter of an exact fit
        const auto area = nk_rect(std::round(x), std::round(baseline) - font.ascent, font.width(text) + 1.f, font.height());
        nk_draw_text(canvas, area, text.data(), static_cast<int>(text.size()), font.handle, Clear, color);
    }

    void haloText(nk_command_buffer* canvas, const Font& font, const float x, const float baseline,
                  const std::string_view text, const nk_color color, const nk_color halo) {
        for (const auto [dx, dy] : {std::pair{-2.f, 0.f}, std::pair{2.f, 0.f}, std::pair{0.f, -2.f}, std::pair{0.f, 2.f}}) {
            draw::text(canvas, font, x + dx, baseline + dy, text, halo);
        }
        draw::text(canvas, font, x, baseline, text, color);
    }

    float baselineIn(const Font& font, const struct nk_rect area) {
        return std::round(area.y + (area.h + font.cap) / 2.f);
    }

    void textIn(nk_command_buffer* canvas, const Font& font, const struct nk_rect area, const std::string_view text,
                const nk_color color, const Align align) {
        float x = area.x;
        if (align != Align::Left) {
            const float width = font.width(text);
            x = align == Align::Center ? area.x + (area.w - width) / 2.f : area.x + area.w - width;
        }
        draw::text(canvas, font, x, baselineIn(font, area), text, color);
    }

    std::vector<std::string> wrap(const Font& font, const std::string_view text, const float width) {
        std::vector<std::string> lines;
        std::string line;
        std::size_t start = 0;
        while (start < text.size()) {
            const auto end = std::min(text.find(' ', start), text.size());
            const std::string word(text.substr(start, end - start));
            std::string candidate = line.empty() ? word : line + " " + word;
            if (!line.empty() && font.width(candidate) > width) {
                lines.push_back(std::move(line));
                line = word;
            } else {
                line = std::move(candidate);
            }
            start = end + 1;
        }
        if (!line.empty()) lines.push_back(std::move(line));
        return lines;
    }

    std::string keyName(const std::string_view key) {
        static constexpr std::pair<std::string_view, std::string_view> Short[] = {
            {"LShift", "SHIFT"}, {"RShift", "SHIFT"}, {"LControl", "CTRL"}, {"RControl", "CTRL"},
            {"LAlt", "ALT"}, {"RAlt", "ALT"}, {"LSystem", "SUPER"}, {"RSystem", "SUPER"},
            {"Escape", "ESC"}, {"Backspace", "BKSP"}, {"PageUp", "PG UP"}, {"PageDown", "PG DN"},
            {"Semicolon", ";"}, {"Comma", ","}, {"Period", "."}, {"Apostrophe", "'"}, {"Slash", "/"},
            {"Backslash", "\\"}, {"Grave", "`"}, {"Equal", "="}, {"Hyphen", "-"}, {"LBracket", "["},
            {"RBracket", "]"}, {"Add", "NUM +"}, {"Subtract", "NUM -"}, {"Multiply", "NUM *"}, {"Divide", "NUM /"},
            {"MouseLeft", "MOUSE L"}, {"MouseRight", "MOUSE R"}, {"MouseMiddle", "MOUSE M"},
            {"MouseExtra1", "MOUSE 4"}, {"MouseExtra2", "MOUSE 5"},
        };
        for (const auto& [from, to] : Short) {
            if (key == from) return std::string(to);
        }
        // Num1 is the 1 above the letters; Numpad1 the keypad's
        if (key.size() == 4 && key.starts_with("Num")) return std::string(key.substr(3));
        if (key.starts_with("Numpad")) return "NUM " + std::string(key.substr(6));
        std::string name(key);
        for (auto& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return name;
    }

    float keycap(nk_command_buffer* canvas, const Font& font, const float x, const float centerY, const std::string_view key,
                 const nk_color fill, const nk_color color) {
        constexpr float PadX = 5.f;
        constexpr float PadY = 3.f;
        const float width = std::round(font.width(key) + 2.f * PadX);
        const float height = font.cap + 2.f * PadY;
        const auto box = nk_rect(std::round(x), std::round(centerY - height / 2.f), width, height);
        stepped(canvas, box, fill, 1.f);
        textIn(canvas, font, box, key, color, Align::Center);
        return width;
    }
}
