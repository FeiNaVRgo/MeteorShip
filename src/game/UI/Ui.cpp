#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <sol/sol.hpp>

#include "engine/UI/Nk.h"
#include "engine/Utility/Reflection.h"

// Ui's frame and look, and the console and frame rate on top.

namespace ms::ui {
    std::string formatTime(const float seconds) {
        const int total = static_cast<int>(seconds);
        return std::format("{}:{:02}", total / 60, total % 60);
    }

    Ui::Ui(sf::RenderWindow& target)
        : window(target),
          nuklear(target, [this](nk_font_atlas& atlas) { kit.addFonts(atlas); }),
          ctx(nuklear.context()),
          stage(std::make_unique<graph::Stage>(kit)) {
        kit.fontsBaked();
        if (const auto* body = kit.font(graph::FontId::Body).handle) nk_style_set_font(ctx, body);
        // hard edges: the look is pixel art
        nuklear.setAntiAliasing(false);
        applyStyle();
    }

    Ui::~Ui() = default;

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

    // ---- a frame ----

    void Ui::beginInput() { nuklear.beginInput(); }

    void Ui::handle(const sf::Event& event) {
        // while the console is open, the mouse is its own
        const bool views = !engine::ui::Console::isOpen();
        if (const auto* press = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (press->button == sf::Mouse::Button::Left && views) stage->pointerPressed(sf::Vector2f(press->position));
        } else if (const auto* release = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (release->button == sf::Mouse::Button::Left && views) stage->pointerReleased(sf::Vector2f(release->position));
        } else if (const auto* move = event.getIf<sf::Event::MouseMoved>()) {
            if (views) stage->pointerMoved(sf::Vector2f(move->position));
        } else if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (views) stage->wheel(sf::Vector2f(wheel->position), wheel->delta);
        } else if (const auto* typed = event.getIf<sf::Event::TextEntered>()) {
            if (views) stage->textEntered(typed->unicode);
        } else if (const auto* key = event.getIf<sf::Event::KeyPressed>()) {
            if (views) stage->keyPressed(engine::utility::enumIdentifier(key->code));
        } else if (event.is<sf::Event::MouseLeft>() || event.is<sf::Event::FocusLost>()) {
            stage->pointerLeft();
        }
        nuklear.handle(event);
    }

    bool Ui::capturesPointer(const sf::Vector2f position) const { return stage->captures(position); }

    bool Ui::consumeInteraction() { return stage->consumeInteraction(); }

    void Ui::endInput() {
        nuklear.endInput();
        // the controllers' handlers run now, before the scene's update and never while drawing
        stage->dispatch();
    }

    // ---- views ----

    void Ui::setLua(sol::state& lua) {
        stage->setLua(lua);
        // the frame rate, over every scene
        fpsView = stage->show("fps");
        stage->model(fpsView)["text"] = "-- FPS";
    }

    graph::Stage::ViewId Ui::show(const std::string_view view) { return stage->show(view); }

    void Ui::hide(const graph::Stage::ViewId view) { stage->hide(view); }

    sol::table Ui::model(const graph::Stage::ViewId view) { return stage->model(view); }

    void Ui::reloadScreens() { stage->reloadAll(); }

    void Ui::setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup) {
        kit.setPictures(std::move(lookup));
    }

    int Ui::pictureNumber(const sf::Sprite* sprite) { return kit.pictureNumber(sprite); }

    void Ui::beginFrame(const float seconds) {
        // a view file or the stylesheet saved since is shown from this frame on
        stage->poll(seconds);
        kit.animate(seconds);
        frameSeconds = seconds;
        messageAge += seconds;
        fpsTime += seconds;
        ++fpsFrames;
        if (fpsTime >= 0.5f) {
            if (auto model = stage->model(fpsView); model.valid()) {
                model["text"] = std::format("{} FPS", static_cast<unsigned>(static_cast<float>(fpsFrames) / fpsTime));
            }
            fpsTime = 0.f;
            fpsFrames = 0;
        }
    }

    void Ui::endFrame(sol::state& lua) {
        const engine::ui::ConsoleStyle style{.font = kit.font(graph::FontId::Mono).handle,
                                             .background = {3, 8, 12, 238},
                                             .border = draw::PanelBorder,
                                             .text = draw::TextDim,
                                             .warning = draw::Warn,
                                             .error = draw::Worse,
                                             .badgeBackground = {70, 14, 26, 225},
                                             .badgeText = draw::Text};
        // every view, then the console over them
        if (beginLayer("Stage")) stage->pulse(frameSeconds, windowSize(), nk_window_get_canvas(ctx));
        nk_end(ctx);

        console.draw(ctx, window.getSize(), lua, style);

        nuklear.render();
    }

    void Ui::toggleConsole() { console.toggle(); }

    void Ui::showMessage(std::string text) {
        message = std::move(text);
        messageAge = 0.f;
    }

    // ---- drawing ----

    bool Ui::beginLayer(const char* name) {
        const auto size = windowSize();
        const auto area = nk_rect(0.f, 0.f, size.x, size.y);
        nk_window_set_bounds(ctx, name, area);
        const bool open = nk_begin(ctx, name, area, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND);
        if (open) nk_push_scissor(nk_window_get_canvas(ctx), area);
        return open;
    }
}
