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

    void Ui::see(const sf::Event& event) {
        if (event.is<sf::Event::MouseLeft>() || event.is<sf::Event::FocusLost>()) stage->pointerLeft();
    }

    engine::input::Handled Ui::handle(const sf::Event& event) {
        bool taken = false;
        if (const auto* press = event.getIf<sf::Event::MouseButtonPressed>()) {
            const sf::Vector2f at(press->position);
            if (press->button == sf::Mouse::Button::Left) {
                taken = stage->pointerPressed(at);
            } else {
                taken = stage->captures(at);
            }
            // the controllers' key(self, name) hear the buttons too, as "MouseLeft"... (the
            // KEYBINDS settings bind them)
            stage->keyPressed(engine::input::inputName(press->button));
        } else if (const auto* release = event.getIf<sf::Event::MouseButtonReleased>()) {
            // (a release comes here only when the press was the views', or nobody's)
            if (release->button == sf::Mouse::Button::Left) stage->pointerReleased(sf::Vector2f(release->position));
        } else if (const auto* move = event.getIf<sf::Event::MouseMoved>()) {
            stage->pointerMoved(sf::Vector2f(move->position));
            taken = stage->dragging();
        } else if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
            taken = stage->captures(sf::Vector2f(wheel->position));
            stage->wheel(sf::Vector2f(wheel->position), wheel->delta);
        } else if (const auto* typed = event.getIf<sf::Event::TextEntered>()) {
            taken = stage->typing();
            stage->textEntered(typed->unicode);
        } else if (const auto* key = event.getIf<sf::Event::KeyPressed>()) {
            taken = stage->typing(); // Backspace, Enter and Escape are the text field's then
            stage->keyPressed(engine::core::enumIdentifier(key->code));
        }
        // the controllers' handlers run now: what they did is there for the next event, and
        // a key one of them took goes no further
        if (stage->dispatch()) taken = true;
        return taken ? engine::input::Handled::Taken : engine::input::Handled::Passed;
    }

    void Ui::ConsoleLayer::see(const sf::Event& event) { owner.nuklear.handle(event); }

    engine::input::Handled Ui::ConsoleLayer::handle(const sf::Event& event) {
        const auto* key = event.getIf<sf::Event::KeyPressed>();
        if (key && (key->code == sf::Keyboard::Key::F12 || (ui::Console::isOpen() && key->code == sf::Keyboard::Key::Escape))) {
            owner.toggleConsole();
            return engine::input::Handled::Taken;
        }
        return engine::input::Handled::Passed;
    }

    void Ui::endInput() {
        nuklear.endInput();
        // anything the input asked for that hasn't run yet, before the scene's update
        (void)stage->dispatch();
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
