#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <sol/sol.hpp>

#include "engine/UI/Nk.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Reflection.h"

// Ui's frame, fonts, look and building blocks, and the console and frame rate on top.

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

        constexpr float ButtonStep = 2.f;
        constexpr float PanelStep = 4.f;
    }

    std::string formatTime(const float seconds) {
        const int total = static_cast<int>(seconds);
        return std::format("{}:{:02}", total / 60, total % 60);
    }

    Ui::Ui(sf::RenderWindow& target)
        : window(target),
          nuklear(target, [this](nk_font_atlas& atlas) { addFonts(atlas); }),
          ctx(nuklear.context()),
          stage(std::make_unique<graph::Stage>(*this)) {
        // only now is the atlas baked, with each font's ascent at its size
        for (const auto& [font, baked] : baking) {
            if (!baked) continue;
            font->handle = &baked->handle;
            font->ascent = baked->info.ascent;
        }
        baking.clear();
        if (fonts.body.handle) nk_style_set_font(ctx, fonts.body.handle);
        // hard edges: the look is pixel art
        nuklear.setAntiAliasing(false);
        applyStyle();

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

    Ui::~Ui() = default;

    void Ui::addFonts(nk_font_atlas& atlas) {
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

    void Ui::applyStyle() {
        using namespace draw;
        auto& style = ctx->style;
        const auto item = [](const nk_color color) { return nk_style_item_color(color); };

        style.text.color = Text;

        // windows draw nothing themselves: each panel draws its own frame (beginPanel)
        auto& win = style.window;
        win.fixed_background = item(Clear);
        win.background = Clear;
        win.border = 2.f;
        win.border_color = PanelBorder;
        win.popup_border = 2.f;
        win.popup_border_color = PanelBorder;
        win.combo_border = 2.f;
        win.combo_border_color = PanelBorder;
        win.group_border = 0.f;
        win.group_border_color = Rule;
        win.tooltip_border_color = PanelBorder;
        win.rounding = 0.f;
        win.padding = nk_vec2(16.f, 16.f);
        win.group_padding = nk_vec2(4.f, 4.f);
        win.popup_padding = nk_vec2(6.f, 6.f);
        win.combo_padding = nk_vec2(6.f, 6.f);
        win.tooltip_padding = nk_vec2(8.f, 6.f);
        win.spacing = nk_vec2(8.f, 8.f);
        win.scrollbar_size = nk_vec2(8.f, 8.f);

        auto& edit = style.edit;
        edit.normal = item(SlotFill);
        edit.hover = item(CyanDeep);
        edit.active = item(CyanDeep);
        edit.border = 2.f;
        edit.border_color = PanelBorder;
        edit.rounding = 0.f;
        edit.cursor_normal = Cyan;
        edit.cursor_hover = Cyan;
        edit.cursor_text_normal = Ink;
        edit.cursor_text_hover = Ink;
        edit.text_normal = Text;
        edit.text_hover = Text;
        edit.text_active = Text;
        edit.selected_normal = CyanMid;
        edit.selected_hover = CyanMid;
        edit.selected_text_normal = Ink;
        edit.selected_text_hover = Ink;
        edit.padding = nk_vec2(8.f, 6.f);

        auto& slider = style.slider;
        slider.normal = item(Clear);
        slider.hover = item(Clear);
        slider.active = item(Clear);
        slider.bar_normal = BarOff;
        slider.bar_hover = BarOff;
        slider.bar_active = BarOff;
        slider.bar_filled = CyanMid;
        slider.cursor_normal = item(Cyan);
        slider.cursor_hover = item(White);
        slider.cursor_active = item(CyanMid);
        slider.cursor_size = nk_vec2(10.f, 18.f);
        slider.bar_height = 4.f;
        slider.rounding = 0.f;

        for (auto* toggle : {&style.checkbox, &style.option}) {
            toggle->normal = item(SlotFill);
            toggle->hover = item(CyanDeep);
            toggle->active = item(CyanDeep);
            toggle->cursor_normal = item(Cyan);
            toggle->cursor_hover = item(Cyan);
            toggle->border = 2.f;
            toggle->border_color = PanelBorder;
            toggle->text_normal = Text;
            toggle->text_hover = Text;
            toggle->text_active = Text;
        }

        auto& combo = style.combo;
        combo.normal = item(SlotFill);
        combo.hover = item(CyanDeep);
        combo.active = item(CyanDeep);
        combo.border = 2.f;
        combo.border_color = PanelBorder;
        combo.rounding = 0.f;
        combo.label_normal = Text;
        combo.label_hover = Text;
        combo.label_active = Text;
        combo.symbol_normal = Cyan;
        combo.symbol_hover = Cyan;
        combo.symbol_active = Cyan;
        combo.button.normal = item(SlotFill);
        combo.button.hover = item(CyanDeep);
        combo.button.active = item(CyanDeep);
        combo.button.text_normal = Cyan;
        combo.button.text_hover = Cyan;
        combo.button.text_active = Cyan;
        combo.button.border = 0.f;

        auto& choice = style.contextual_button;
        choice.normal = item(PanelFill);
        choice.hover = item(CyanDeep);
        choice.active = item(CyanDeep);
        choice.text_normal = Text;
        choice.text_hover = Cyan;
        choice.text_active = Cyan;
        choice.rounding = 0.f;

        for (auto* scroll : {&style.scrollv, &style.scrollh}) {
            scroll->normal = item(Clear);
            scroll->hover = item(Clear);
            scroll->active = item(Clear);
            scroll->cursor_normal = item(PanelBorder);
            scroll->cursor_hover = item(CyanMid);
            scroll->cursor_active = item(Cyan);
            scroll->border = 0.f;
            scroll->rounding = 0.f;
            scroll->rounding_cursor = 0.f;
            scroll->show_buttons = nk_false;
        }
    }

    sf::Vector2f Ui::windowSize() const { return sf::Vector2f(window.getSize()); }

    struct nk_image Ui::dither() const {
        return nk_subimage_handle(nk_handle_id(static_cast<int>(ditherTexture.getNativeHandle())), 4, 4,
                                  nk_rect(0.f, 0.f, 4.f, 4.f));
    }

    // ---- a frame ----

    void Ui::beginInput() { nuklear.beginInput(); }

    void Ui::handle(const sf::Event& event) {
        // while the console is open, the mouse is its own
        const bool views = !engine::ui::Console::isOpen();
        // the loadout's drag and drop takes the left button itself; the views get the mouse too
        if (const auto* press = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (press->button == sf::Mouse::Button::Left) {
                pointerPressed(sf::Vector2f(press->position));
                if (views) stage->pointerPressed(sf::Vector2f(press->position));
            }
        } else if (const auto* release = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (release->button == sf::Mouse::Button::Left) {
                pointerReleased(sf::Vector2f(release->position));
                if (views) stage->pointerReleased(sf::Vector2f(release->position));
            }
        } else if (const auto* move = event.getIf<sf::Event::MouseMoved>()) {
            pointerMoved(sf::Vector2f(move->position));
            if (views) stage->pointerMoved(sf::Vector2f(move->position));
        } else if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (views) stage->wheel(sf::Vector2f(wheel->position), wheel->delta);
        } else if (const auto* typed = event.getIf<sf::Event::TextEntered>()) {
            if (views) stage->textEntered(typed->unicode);
        } else if (const auto* key = event.getIf<sf::Event::KeyPressed>()) {
            if (views) stage->keyPressed(engine::utility::enumIdentifier(key->code));
        } else if (event.is<sf::Event::MouseLeft>()) {
            loadoutState.pointer.reset();
            stage->pointerLeft();
        } else if (event.is<sf::Event::FocusLost>()) {
            loadoutState.pointer.reset();
            loadoutState.drag.reset();
            stage->pointerLeft();
        }
        nuklear.handle(event);
    }

    void Ui::endInput() {
        nuklear.endInput();
        // the controllers' handlers run now, before the scene's update and never while drawing
        stage->dispatch();
    }

    // ---- views ----

    void Ui::setLua(sol::state& lua) { stage->setLua(lua); }

    graph::Stage::ViewId Ui::show(const std::string_view view) { return stage->show(view); }

    void Ui::hide(const graph::Stage::ViewId view) { stage->hide(view); }

    sol::table Ui::model(const graph::Stage::ViewId view) { return stage->model(view); }

    void Ui::reloadScreens() { stage->reloadAll(); }

    const draw::Font& Ui::font(const graph::FontId id) const {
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

    void Ui::setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup) {
        pictureLookup = std::move(lookup);
        namedPictures.clear();
    }

    const sf::Sprite* Ui::picture(const std::variant<int, std::string>& image) const {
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

    void Ui::beginFrame(const float seconds) {
        // a view file or the stylesheet saved since is shown from this frame on
        stage->poll(seconds);
        for (auto& [name, picture] : namedPictures) picture.update(seconds);
        frameSeconds = seconds;
        time += seconds;
        messageAge += seconds;
        fpsTime += seconds;
        ++fpsFrames;
        if (fpsTime >= 0.5f) {
            fpsText = std::format("{} FPS", static_cast<unsigned>(static_cast<float>(fpsFrames) / fpsTime));
            fpsTime = 0.f;
            fpsFrames = 0;
        }
    }

    void Ui::endFrame(sol::state& lua) {
        const engine::ui::ConsoleStyle style{.font = fonts.mono.handle,
                                             .background = {3, 8, 12, 238},
                                             .border = draw::PanelBorder,
                                             .text = draw::TextDim,
                                             .warning = draw::Warn,
                                             .error = draw::Worse,
                                             .badgeBackground = {70, 14, 26, 225},
                                             .badgeText = draw::Text};
        // the views, behind the C++ screens still drawn above (the loadout, the shop...)
        if (beginLayer("Stage", true)) stage->pulse(frameSeconds, windowSize(), canvas());
        nk_end(ctx);

        console.draw(ctx, window.getSize(), lua, style);

        if (beginLayer("Fps", true)) {
            const auto size = windowSize();
            const float width = fonts.mono.width(fpsText);
            draw::text(canvas(), fonts.mono, size.x - width - 8.f, size.y - 8.f, fpsText, draw::Label);
        }
        nk_end(ctx);

        nuklear.render();
    }

    void Ui::toggleConsole() { console.toggle(); }

    void Ui::showMessage(std::string text) {
        message = std::move(text);
        messageAge = 0.f;
    }

    // ---- building blocks ----

    bool Ui::beginPanel(const char* name, const struct nk_rect bounds, const Look look, const nk_flags flags) {
        nk_window_set_bounds(ctx, name, bounds);
        const bool open = nk_begin(ctx, name, bounds, NK_WINDOW_NO_SCROLLBAR | flags);
        if (open && look != Look::None) {
            // Nuklear clips a window to inside its padding; the frame goes out to its edge
            auto* paint = canvas();
            const auto inside = paint->clip;
            nk_push_scissor(paint, bounds);
            const auto glass = dither();
            draw::frame(paint, bounds, draw::PanelBorder, draw::PanelFill, PanelStep, 2.f, look == Look::Glass ? &glass : nullptr);
            nk_push_scissor(paint, inside);
        }
        return open;
    }

    void Ui::endPanel() { nk_end(ctx); }

    bool Ui::beginLayer(const char* name, const bool background) {
        const auto size = windowSize();
        const auto bounds = nk_rect(0.f, 0.f, size.x, size.y);
        nk_flags flags = NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR;
        if (background) flags |= NK_WINDOW_BACKGROUND;
        nk_window_set_bounds(ctx, name, bounds);
        const bool open = nk_begin(ctx, name, bounds, flags);
        // a layer draws anywhere on the screen, padding or not
        if (open) nk_push_scissor(canvas(), bounds);
        return open;
    }

    nk_command_buffer* Ui::canvas() const { return nk_window_get_canvas(ctx); }

    Ui::Cell Ui::cell() {
        Cell result;
        const auto state = nk_widget(&result.rect, ctx);
        result.valid = state != NK_WIDGET_INVALID;
        // another window on top, or the mouse off this cell, makes it read-only
        result.input = state == NK_WIDGET_VALID && ctx->current && !(ctx->current->layout->flags & NK_WINDOW_ROM);
        return result;
    }

    bool Ui::hovering(const struct nk_rect area) const {
        if (!ctx->current || (ctx->current->layout->flags & NK_WINDOW_ROM)) return false;
        return nk_input_is_mouse_hovering_rect(&ctx->input, area);
    }

    void Ui::label(const std::string_view text, const draw::Font& font, const nk_color color, const draw::Align align) {
        const auto place = cell();
        if (place.valid) draw::textIn(canvas(), font, place.rect, text, color, align);
    }

    void Ui::wrapped(const std::string_view text, const draw::Font& font, const nk_color color, const float width) {
        const auto lines = draw::wrap(font, text, width);
        if (lines.empty()) return;
        const float lineGap = std::round(font.cap * 2.f);
        nk_layout_row_dynamic(ctx, lineGap * static_cast<float>(lines.size()), 1);
        const auto place = cell();
        if (!place.valid) return;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const float top = place.rect.y + lineGap * static_cast<float>(i);
            draw::text(canvas(), font, place.rect.x, top + std::round((lineGap + font.cap) / 2.f), lines[i], color);
        }
    }

    bool Ui::button(const std::string_view text, const ButtonStyle style, const bool enabled) {
        const auto place = cell();
        if (!place.valid) return false;
        return drawButton(place.rect, text, style, enabled, place.input);
    }

    bool Ui::drawButton(const struct nk_rect area, const std::string_view text, const ButtonStyle style, const bool enabled,
                        const bool input) {
        using namespace draw;
        const auto& mouse = ctx->input;
        const bool live = enabled && input && ctx->current && !(ctx->current->layout->flags & NK_WINDOW_ROM);
        const bool hover = live && nk_input_is_mouse_hovering_rect(&mouse, area);
        const bool down = hover && nk_input_is_mouse_down(&mouse, NK_BUTTON_LEFT);
        const bool clicked = live && nk_input_is_mouse_click_in_rect(&mouse, NK_BUTTON_LEFT, area);

        nk_color border = CyanMid, fill = SlotFill, color = Cyan;
        switch (style) {
            case ButtonStyle::Primary:
                border = down ? CyanMid : hover ? nk_color{200, 250, 255, 255} : Cyan;
                fill = border;
                color = Ink;
                break;
            case ButtonStyle::Secondary:
                border = hover ? Cyan : CyanMid;
                fill = down || hover ? CyanDeep : SlotFill;
                color = hover ? Text : Cyan;
                break;
            case ButtonStyle::Danger:
                border = Worse;
                fill = hover ? nk_color{48, 12, 22, 255} : SlotFill;
                color = Worse;
                break;
            case ButtonStyle::Tab:
                border = hover ? CyanMid : Rule;
                fill = hover ? CyanDeep : SlotFill;
                color = hover ? Text : Label;
                break;
            case ButtonStyle::TabActive:
                border = Cyan;
                fill = CyanDeep;
                color = Text;
                break;
        }
        if (!enabled) {
            border = Rule;
            fill = SlotFill;
            color = Label;
        }
        auto* paint = canvas();
        frame(paint, area, border, fill, ButtonStep);
        // a primary button stands on a darker edge until it is pressed in
        if (style == ButtonStyle::Primary && enabled && !down) {
            rect(paint, nk_rect(area.x + 2.f * ButtonStep, area.y + area.h - 3.f, area.w - 4.f * ButtonStep, 3.f), CyanMid);
        }
        textIn(paint, fonts.labelBold, down ? nk_rect(area.x, area.y + 1.f, area.w, area.h) : area, text, color, Align::Center);
        return clicked;
    }

    void Ui::skip(const int count) {
        for (int i = 0; i < count; ++i) (void)cell();
    }

    void Ui::heading(const std::string_view text) {
        nk_layout_row_dynamic(ctx, 14.f, 1);
        label(text, fonts.label, draw::Label);
    }

    void Ui::rule() {
        nk_layout_row_dynamic(ctx, 2.f, 1);
        const auto place = cell();
        if (place.valid) draw::rect(canvas(), place.rect, draw::Rule);
    }

    void Ui::spacer(const float height) {
        nk_layout_row_dynamic(ctx, height, 1);
        skip();
    }
}
