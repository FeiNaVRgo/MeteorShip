#include "game/Screens/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <sol/sol.hpp>

#include "engine/Core/Reflection.h"
#include "engine/Input/Bindings.h"
#include "ui/Nuklear/Nk.h"
#include "ui/Nuklear/NuklearStyle.h"

// Ui's frame and look, and the console and frame rate on top.

namespace ms::screens {
    std::string formatTime(const float seconds) {
        const int total = static_cast<int>(seconds);
        return std::format("{}:{:02}", total / 60, total % 60);
    }

    Ui::Ui(sf::RenderWindow& target)
        : window(target),
          nuklear(target, [this](nk_font_atlas& atlas) { look.addFonts(atlas); }),
          ctx(nuklear.context()),
          stage(std::make_unique<ui::graph::Stage>(look)) {
        look.fontsBaked();
        if (const auto* body = look.font(ui::graph::FontId::Body).handle) nk_style_set_font(ctx, body);
        // hard edges: the look is pixel art
        nuklear.setAntiAliasing(false);
        ui::nuklear::styleNuklear(ctx, look.theme());
    }

    Ui::~Ui() = default;

    sf::Vector2f Ui::windowSize() const { return sf::Vector2f(window.getSize()); }

    // ---- a frame ----

    void Ui::beginInput() { nuklear.beginInput(); }

    void Ui::handle(const sf::Event& event) {
        // while the console is open, the mouse is its own
        const bool views = !ui::Console::isOpen();
        if (const auto* press = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (press->button == sf::Mouse::Button::Left && views) stage->pointerPressed(sf::Vector2f(press->position));
            // the controllers' key(self, name) hear the buttons too, as "MouseLeft"... (the
            // KEYBINDS settings bind them)
            if (views) stage->keyPressed(engine::input::inputName(press->button));
        } else if (const auto* release = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (release->button == sf::Mouse::Button::Left && views) stage->pointerReleased(sf::Vector2f(release->position));
        } else if (const auto* move = event.getIf<sf::Event::MouseMoved>()) {
            if (views) stage->pointerMoved(sf::Vector2f(move->position));
        } else if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (views) stage->wheel(sf::Vector2f(wheel->position), wheel->delta);
        } else if (const auto* typed = event.getIf<sf::Event::TextEntered>()) {
            if (views) stage->textEntered(typed->unicode);
        } else if (const auto* key = event.getIf<sf::Event::KeyPressed>()) {
            if (views) stage->keyPressed(engine::core::enumIdentifier(key->code));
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
        luaSet = true;
        // the frame rate, over every scene
        showFps(fpsShown);
    }

    void Ui::showFps(const bool shown) {
        fpsShown = shown;
        if (!luaSet) return;
        if (shown && !fpsView) {
            fpsView = stage->show("fps");
            stage->model(fpsView)["text"] = "-- FPS";
            fpsTime = 0.f;
            fpsFrames = 0;
        } else if (!shown && fpsView) {
            stage->hide(fpsView);
            fpsView = 0;
        }
    }

    void Ui::windowRecreated() { nuklear.windowRecreated(); }

    ui::graph::Stage::ViewId Ui::show(const std::string_view view) { return stage->show(view); }

    void Ui::hide(const ui::graph::Stage::ViewId view) { stage->hide(view); }

    sol::table Ui::model(const ui::graph::Stage::ViewId view) { return stage->model(view); }

    void Ui::reloadScreens() { stage->reloadAll(); }

    void Ui::setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup) {
        look.setPictures(std::move(lookup));
    }

    int Ui::pictureNumber(const sf::Sprite* sprite) { return look.pictureNumber(sprite); }

    void Ui::beginFrame(const float seconds) {
        // a view file or the stylesheet saved since is shown from this frame on
        stage->poll(seconds);
        look.animate(seconds);
        frameSeconds = seconds;
        messageAge += seconds;
        fpsTime += seconds;
        ++fpsFrames;
        if (fpsTime >= 0.5f) {
            if (auto model = fpsView ? stage->model(fpsView) : sol::table(); model.valid()) {
                model["text"] = std::format("{} FPS", static_cast<unsigned>(static_cast<float>(fpsFrames) / fpsTime));
            }
            fpsTime = 0.f;
            fpsFrames = 0;
        }
    }

    void Ui::endFrame(sol::state& lua) {
        const ui::ConsoleStyle style{.font = look.font(ui::graph::FontId::Mono).handle,
                                     .background = {3, 8, 12, 238},
                                     .border = look.color("panel-border"),
                                     .text = look.color("text-dim"),
                                     .warning = look.color("warn"),
                                     .error = look.color("worse"),
                                     .badgeBackground = {70, 14, 26, 225},
                                     .badgeText = look.color("text")};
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
