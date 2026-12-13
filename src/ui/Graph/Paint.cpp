#include "ui/Graph/Paint.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "ui/Graph/Layout.h"
#include "ui/Graph/Theme.h"

namespace ms::ui::graph {
    namespace {
        constexpr float ComboArrow = 22.f;
        constexpr float CheckGap = 8.f;

        const draw::Font& fontOf(const Node& node, const Toolkit& toolkit) {
            return toolkit.font(static_cast<FontId>(node.choice(Prop::Font, static_cast<int>(FontId::Body))));
        }

        nk_color fade(const nk_color color, const float opacity) {
            return opacity >= 1.f ? color : draw::faded(color, opacity);
        }

        struct nk_rect intersect(const struct nk_rect a, const struct nk_rect b) {
            const float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
            const float x1 = std::min(a.x + a.w, b.x + b.w), y1 = std::min(a.y + a.h, b.y + b.h);
            return nk_rect(x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0));
        }

        Pos defaultAlignment(const Kind kind) {
            switch (kind) {
                case Kind::Button:
                case Kind::ToggleButton:
                case Kind::KeyCap: return {0.5f, 0.5f};
                default: return {0.f, 0.5f};
            }
        }
    }

    struct nk_rect bounds(const Node& node) { return nk_rect(node.x, node.y, node.width, node.height); }

    struct nk_rect contentArea(const Node& node) {
        const auto pad = node.insets(Prop::Padding);
        return nk_rect(node.x + pad.left, node.y + pad.top, std::max(0.f, node.width - pad.width()),
                       std::max(0.f, node.height - pad.height()));
    }

    Painter::Painter(nk_command_buffer* canvas, const Toolkit& toolkit, std::function<void(Node&)> drawCanvas, const float time)
        : canvas(canvas), toolkit(toolkit), time(time), drawCanvas(std::move(drawCanvas)) {}

    void Painter::box(const Node& node, const struct nk_rect area, const float opacity) const {
        const auto background = fade(node.color(Prop::Background), opacity);
        const auto border = fade(node.color(Prop::BorderColor), opacity);
        const float width = node.number(Prop::BorderWidth);
        const float step = node.number(Prop::CornerStep);
        const auto look = static_cast<Look>(node.choice(Prop::Look));
        if (look == Look::Glass) {
            const auto dither = toolkit.dither();
            draw::frame(canvas, area, border, background, step, width, &dither);
        } else if (look == Look::Dashed) {
            draw::rect(canvas, area, background);
            draw::dashed(canvas, area, border, std::max(1.f, width));
        } else if (width > 0.f && border.a > 0) {
            draw::frame(canvas, area, border, background, step, width);
        } else if (background.a > 0) {
            if (step > 0.f) draw::stepped(canvas, area, background, step);
            else draw::rect(canvas, area, background);
        }
    }

    void Painter::text(const Node& node, const struct nk_rect area, const float opacity, const float offsetY) const {
        const auto& font = fontOf(node, toolkit);
        // a text that doesn't wrap is its one line, used as it is
        const bool wraps = node.flag(Prop::WrapText);
        const auto wrapped = wraps ? linesOf(node, node.width, toolkit) : std::vector<std::string>{};
        const std::size_t count = wraps ? wrapped.size() : (node.text.empty() ? 0 : 1);
        if (count == 0) return;
        auto align = node.pos(Prop::Alignment, defaultAlignment(node.kind));
        if (align.y < 0.f) align.y = 0.5f; // on a baseline: its box was placed for that
        const auto color = fade(node.color(Prop::TextFill, theme().text), opacity);
        const bool halo = node.flag(Prop::Halo);
        const float line = lineHeight(font);
        const float total = line * static_cast<float>(count);
        const float top = area.y + (area.h - total) * align.y + offsetY;
        for (std::size_t i = 0; i < count; ++i) {
            const std::string_view words = wraps ? std::string_view(wrapped[i]) : std::string_view(node.text);
            const auto row = nk_rect(area.x, top + line * static_cast<float>(i), area.w, line);
            // a node's own text is measured once for as long as it stays the same
            const float width = wraps ? font.width(words) : textWidth(node, toolkit);
            const float x = area.x + (area.w - width) * align.x;
            const float baseline = draw::baselineIn(font, row);
            if (halo) draw::haloText(canvas, font, x, baseline, words, color, fade(theme().halo, opacity));
            else draw::text(canvas, font, x, baseline, words, color);
        }
    }

    void Painter::content(Node& node, const float opacity) {
        const auto area = contentArea(node);
        switch (node.kind) {
            case Kind::Label: text(node, area, opacity); return;
            case Kind::Button:
            case Kind::ToggleButton: {
                // a button that stands on a lit edge until it is pressed in
                const auto edge = fade(node.color(Prop::EdgeColor), opacity);
                const float step = node.number(Prop::CornerStep);
                if (edge.a > 0) draw::rect(canvas, nk_rect(node.x + 2.f * step, node.y + node.height - 3.f, node.width - 4.f * step, 3.f), edge);
                text(node, area, opacity, node.number(Prop::PressOffset));
                return;
            }
            case Kind::CheckBox: {
                const float side = node.number(Prop::MarkSize, 16.f);
                const auto square = nk_rect(area.x, std::round(area.y + (area.h - side) / 2.f), side, side);
                const auto border = fade(node.color(Prop::BorderColor, theme().border), opacity);
                const auto fill = fade(node.color(Prop::Background, theme().field), opacity);
                draw::frame(canvas, square, border, fill, 0.f, node.number(Prop::BorderWidth, 2.f));
                if (node.selected) draw::rect(canvas, draw::inset(square, 4.f), fade(node.color(Prop::MarkColor, theme().accent), opacity));
                if (!node.text.empty()) {
                    const auto& font = fontOf(node, toolkit);
                    draw::textIn(canvas, font, nk_rect(square.x + side + CheckGap, area.y, area.w - side - CheckGap, area.h), node.text,
                                 fade(node.color(Prop::TextFill, theme().text), opacity));
                }
                return;
            }
            case Kind::Slider: {
                const float thumb = node.number(Prop::MarkSize, 10.f);
                const float min = node.number(Prop::Min), max = node.number(Prop::Max, 1.f);
                const float fraction = max > min ? std::clamp((static_cast<float>(node.value) - min) / (max - min), 0.f, 1.f) : 0.f;
                const float middle = std::round(area.y + area.h / 2.f);
                draw::rect(canvas, nk_rect(area.x, middle - 2.f, area.w, 4.f), fade(node.color(Prop::OffColor, theme().off), opacity));
                const float at = std::round(area.x + (area.w - thumb) * fraction);
                draw::rect(canvas, nk_rect(area.x, middle - 2.f, at - area.x + thumb / 2.f, 4.f),
                           fade(node.color(Prop::Background, theme().accentMid), opacity));
                // the handle: a dot as wide as markSize
                nk_fill_circle(canvas, nk_rect(at, middle - thumb / 2.f, thumb, thumb), fade(node.color(Prop::MarkColor, theme().accent), opacity));
                return;
            }
            case Kind::ComboBox: {
                const auto index = static_cast<std::size_t>(std::max(0.0, std::round(node.value) - 1.0));
                if (index < node.items.size()) {
                    const auto& font = fontOf(node, toolkit);
                    draw::textIn(canvas, font, nk_rect(area.x, area.y, area.w - ComboArrow, area.h), node.items[index],
                                 fade(node.color(Prop::TextFill, theme().text), opacity));
                }
                // the arrow down on the right
                const float cx = std::round(node.x + node.width - ComboArrow / 2.f - 2.f);
                const float cy = std::round(node.y + node.height / 2.f);
                nk_fill_triangle(canvas, cx - 6.f, cy - 4.f, cx + 6.f, cy - 4.f, cx, cy + 4.f, fade(node.color(Prop::MarkColor, theme().accent), opacity));
                return;
            }
            case Kind::ImageView: {
                if (const auto* picture = toolkit.picture(node.image)) {
                    const draw::Fit fit{.most = node.number(Prop::ImageScale), .bottom = node.flag(Prop::ImageBottom)};
                    draw::sprite(canvas, area, *picture, fade(node.color(Prop::Tint, draw::White), opacity), fit);
                }
                return;
            }
            case Kind::Bar: {
                const auto on = fade(node.color(Prop::MarkColor, theme().accent), opacity);
                const auto off = fade(node.color(Prop::OffColor, theme().off), opacity);
                const auto fraction = static_cast<float>(node.value);
                switch (static_cast<BarStyle>(node.choice(Prop::BarStyle))) {
                    case BarStyle::Ticks: draw::ticks(canvas, area, fraction, on, off); break;
                    case BarStyle::Cells: draw::cells(canvas, area, fraction, static_cast<int>(node.number(Prop::Cells, 10.f)), on, off); break;
                    case BarStyle::Blocks:
                    case BarStyle::BlocksLeft: {
                        const int count = std::max(1, static_cast<int>(node.number(Prop::Cells, 10.f)));
                        const float step = std::max(2.f, std::floor((area.w + 2.f) / static_cast<float>(count)));
                        const int lit = static_cast<int>(std::lround(std::clamp(fraction, 0.f, 1.f) * static_cast<float>(count)));
                        const bool fromRight = static_cast<BarStyle>(node.choice(Prop::BarStyle)) == BarStyle::BlocksLeft;
                        for (int i = 0; i < count; ++i) {
                            const float offset = static_cast<float>(i) * step;
                            const float x = fromRight ? area.x + area.w - offset - (step - 2.f) : area.x + offset;
                            draw::rect(canvas, nk_rect(x, area.y, step - 2.f, area.h), i < lit ? on : off);
                        }
                        break;
                    }
                    case BarStyle::Fill:
                        draw::rect(canvas, area, off);
                        draw::rect(canvas, nk_rect(area.x, area.y, std::round(area.w * std::clamp(fraction, 0.f, 1.f)), area.h), on);
                        break;
                }
                return;
            }
            case Kind::KeyCap: {
                const auto& font = fontOf(node, toolkit);
                (void)draw::keycap(canvas, font, area.x, area.y + area.h / 2.f, node.text,
                                   fade(node.color(Prop::Background, theme().border), opacity),
                                   fade(node.color(Prop::TextFill, theme().text), opacity));
                return;
            }
            case Kind::Canvas:
                if (drawCanvas) drawCanvas(node);
                return;
            case Kind::TextField: {
                const auto& font = fontOf(node, toolkit);
                const auto color = fade(node.color(Prop::TextFill, theme().text), opacity);
                const float baseline = draw::baselineIn(font, area);
                draw::text(canvas, font, area.x, baseline, node.text, color);
                // the caret after the text, blinking while it is typed into
                if ((node.pseudo & PseudoState::Focused) != 0 && std::fmod(time, 1.f) < 0.55f) {
                    draw::rect(canvas, nk_rect(std::round(area.x + textWidth(node, toolkit) + 1.f), baseline - font.cap - 2.f, 2.f, font.cap + 4.f),
                               fade(node.color(Prop::MarkColor, theme().accent), opacity));
                }
                return;
            }
            default: return;
        }
    }

    void Painter::paint(Node& node, const float parentOpacity) {
        if (!node.shown()) return;
        const float opacity = parentOpacity * std::clamp(node.number(Prop::Opacity, 1.f), 0.f, 1.f);
        if (opacity <= 0.f) return;
        // a KeyCap, CheckBox and Slider draw their own; everything else may have a box
        if (node.kind != Kind::KeyCap && node.kind != Kind::CheckBox && node.kind != Kind::Slider && node.kind != Kind::Repeat) {
            box(node, bounds(node), opacity);
        }

        const bool clip = node.kind == Kind::ScrollPane || node.kind == Kind::Canvas || node.flag(Prop::Clip);
        const auto outer = canvas->clip;
        if (clip) nk_push_scissor(canvas, intersect(outer, bounds(node)));
        content(node, opacity);
        for (auto& child : node.children) paint(*child, opacity);
        if (clip) nk_push_scissor(canvas, outer);
        // a scroll pane whose content is taller shows where it is scrolled to
        if (node.kind == Kind::ScrollPane && !node.children.empty() && node.children.front()->height > node.height + 0.5f) {
            const float total = node.children.front()->height;
            const float thumb = std::max(16.f, std::round(node.height * node.height / total));
            const float top = node.y + std::round((node.height - thumb) * node.scroll / std::max(1.f, total - node.height));
            draw::rect(canvas, nk_rect(node.x + node.width - 4.f, top, 4.f, thumb), fade(node.color(Prop::MarkColor, theme().border), opacity));
        }
    }

    float comboItemHeight(const Node& combo, const Toolkit& toolkit) { return std::max(26.f, lineHeight(fontOf(combo, toolkit)) + 8.f); }

    struct nk_rect comboListArea(const Node& combo, const Toolkit& toolkit) {
        const float item = comboItemHeight(combo, toolkit);
        const float height = std::min(220.f, item * static_cast<float>(combo.items.size()) + 4.f);
        return nk_rect(combo.x, combo.y + combo.height + 2.f, combo.width, height);
    }

    void Painter::comboList(const Node& combo, const int hovered) const {
        const auto area = comboListArea(combo, toolkit);
        draw::frame(canvas, area, combo.color(Prop::BorderColor, theme().border), theme().panel, 0.f, 2.f);
        const auto& font = fontOf(combo, toolkit);
        const float item = comboItemHeight(combo, toolkit);
        const auto outer = canvas->clip;
        nk_push_scissor(canvas, draw::inset(area, 2.f));
        for (std::size_t i = 0; i < combo.items.size(); ++i) {
            const auto row = nk_rect(area.x + 2.f, area.y + 2.f + item * static_cast<float>(i), area.w - 4.f, item);
            const bool lit = static_cast<int>(i) == hovered;
            if (lit) draw::rect(canvas, row, theme().accentDeep);
            draw::textIn(canvas, font, nk_rect(row.x + 8.f, row.y, row.w - 16.f, row.h), combo.items[i], lit ? theme().accent : theme().text);
        }
        nk_push_scissor(canvas, outer);
    }

    void Painter::tooltip(const std::string_view words, const float x, const float y, const float right, const float bottom) const {
        const auto& font = toolkit.font(FontId::Small);
        const auto lines = draw::wrap(font, words, 300.f);
        if (lines.empty()) return;
        float widest = 0.f;
        for (const auto& line : lines) widest = std::max(widest, font.width(line));
        const float lineGap = std::round(font.cap * 2.f);
        const float w = std::ceil(widest) + 16.f;
        const float h = lineGap * static_cast<float>(lines.size()) + 10.f;
        // below right of the mouse, turned back in at the window's edges
        const float left = std::round(std::min(x + 14.f, right - w - 4.f));
        const float top = std::round(std::min(y + 18.f, bottom - h - 4.f));
        draw::frame(canvas, nk_rect(left, top, w, h), theme().border, theme().panel, 0.f, 2.f);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const float rowTop = top + 5.f + lineGap * static_cast<float>(i);
            draw::text(canvas, font, left + 8.f, rowTop + std::round((lineGap + font.cap) / 2.f), lines[i], theme().textDim);
        }
    }

    double sliderValueAt(const Node& slider, const float x) {
        const auto area = contentArea(slider);
        const float thumb = slider.number(Prop::MarkSize, 10.f);
        const double min = slider.number(Prop::Min), max = slider.number(Prop::Max, 1.f);
        const double step = slider.number(Prop::Step, 0.f);
        const double fraction = std::clamp((x - area.x - thumb / 2.f) / std::max(1.f, area.w - thumb), 0.f, 1.f);
        double value = min + fraction * (max - min);
        if (step > 0.0) value = min + std::round((value - min) / step) * step;
        return std::clamp(value, min, max);
    }
}
