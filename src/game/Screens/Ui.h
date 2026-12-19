#ifndef METEORSHIP_UI_H
#define METEORSHIP_UI_H

// Everything on screen that isn't the game world: the one place the game's UI lives.
//
// Game owns the Ui: the Ui is the input layer of the views (engine/Input/InputStack.h,
// LayerPlace::Ui) and has the console's (consoleLayer(), LayerPlace::Tools), which Game puts
// in the App's input stack; it lets the current scene draw its screens with it, then calls
// endFrame, which adds the console and the frame rate and draws it all. Ui owns Nuklear,
// the look (ui::Look: fonts, colours and pictures, from assets/screens/look.json) and the
// console.
//
// Every screen is a view; Ui.cpp keeps the console (F12, a ui library tool) and the layer
// the views are drawn in. UiHudData.cpp writes the HUD's and item cards' models.
//
// Ui is also the stage the views are shown on (UI_SCREENS.md): screens made of a view file
// and a Lua controller, kept in the ui library's scene graph (ui/Graph), are shown, fed the
// mouse and drawn by its ui::graph::Stage, in its Look.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <sol/forward.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Input/InputStack.h"
#include "game/Screens/UiViews.h"
#include "ui/Console.h"
#include "ui/Graph/Stage.h"
#include "ui/Look.h"
#include "ui/Nuklear/NuklearUi.h"

namespace sf {
    class Event;
    class RenderWindow;
    class Sprite;
}

namespace ms::inventory {
    struct ItemInfo;
    class Item;
    class Spell;
    class Turret;
}

namespace ms::screens {
    class Ui final : public engine::input::InputLayer {
        // F12 opens and closes the console, as does Escape while it is open; while it is
        // open, no input gets past it. Every window event goes into Nuklear, which the
        // console types with.
        class ConsoleLayer final : public engine::input::InputLayer {
            Ui& owner;

        public:
            explicit ConsoleLayer(Ui& ui) : owner(ui) {}
            void see(const sf::Event& event) override;
            engine::input::Handled handle(const sf::Event& event) override;
            [[nodiscard]] bool blocks() const override { return ui::Console::isOpen(); }
        };

    public:
        explicit Ui(sf::RenderWindow& window);
        ~Ui() override;
        Ui(const Ui&) = delete;
        Ui& operator=(const Ui&) = delete;

        // ---- a frame: input, then the scene's screens, then endFrame ----

        void beginInput();
        // ---- the views' input layer: a press on a node that takes the mouse, a key a
        // controller's key(self, name) takes (returns true), and everything while a text
        // field is typed into are the views'; the rest goes on to the game ----
        void see(const sf::Event& event) override;
        engine::input::Handled handle(const sf::Event& event) override;
        [[nodiscard]] bool blocks() const override { return stage->typing(); }
        // the console's layer (F12), for the top of the stack
        [[nodiscard]] engine::input::InputLayer& consoleLayer() { return consoleKeys; }
        void endInput();
        // before the scene draws; `seconds` since the last frame
        void beginFrame(float seconds);
        // the console (or its error badge) and the frame rate on top, then everything to the window
        void endFrame(sol::state& lua);
        // F12
        void toggleConsole();
        // the window was made anew (fullscreen switched): Nuklear's OpenGL objects for it
        void windowRecreated();
        // the frame rate in the corner, over every scene (Settings -> WINDOW)
        void showFps(bool shown);

        // ---- views: a view file and its Lua controller (UI_SCREENS.md) ----

        // the Lua state the controllers run in (before any view is shown)
        void setLua(sol::state& lua);
        // shows assets/screens/<name>.xml over the views already shown; a scene shows its own
        // when it starts and hides it when it ends
        ui::graph::Stage::ViewId show(std::string_view view);
        void hide(ui::graph::Stage::ViewId view);
        // the table the view's ${bindings} read, for the game to fill (the HUD's readings)
        [[nodiscard]] sol::table model(ui::graph::Stage::ViewId view);
        // F5: every view file and the stylesheet read again, every view made anew
        void reloadScreens();
        // where an <ImageView image="name"> finds a sprite by its name (the asset manager's); the
        // UI animates each one it shows (a portrait blinks)
        void setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup);
        // a number for this picture, the same for the whole game, for a model's <ImageView image="${n}">
        int pictureNumber(const sf::Sprite* sprite);

        // where the node with that fx:id in that view was laid out, if it is shown
        [[nodiscard]] std::optional<sf::FloatRect> nodeBounds(ui::graph::Stage::ViewId view, std::string_view id) const;
        // an item's card for a view's model (item_card.xml, UI_SCREENS.md): its name, kind and
        // the kind's colours, what it does, its numbers, its picture's number, and a turret's spells
        [[nodiscard]] sol::table itemCardModel(sol::state_view lua, const inventory::Item& item);
        [[nodiscard]] sol::table itemCardModel(sol::state_view lua, const inventory::Spell& spell);
        [[nodiscard]] sol::table itemCardModel(sol::state_view lua, const inventory::Turret& turret);

        // ---- a run ----

        // The run's readings (hull, turrets, abilities, wave, score, news; the last message
        // for a few seconds) written into `data`, the table the HUD's layout reads. The HUD
        // itself is assets/screens/hud.xml and scripts/lua/ui/hud.lua.
        void hudData(const CombatHudView& view, const sol::table& data);
        // a line under the HUD ("Moved Spark."), shown for a few seconds
        void showMessage(std::string message);


    private:
        sf::RenderWindow& window;
        // the fonts (baked into nuklear's atlas as it is made), colours, dither and pictures
        ui::Look look;
        ui::nuklear::NuklearUi nuklear;
        nk_context* ctx = nullptr;
        ui::Console console;
        ConsoleLayer consoleKeys{*this};
        // the views and their scene graphs
        std::unique_ptr<ui::graph::Stage> stage;
        float frameSeconds = 0.f;
        std::string message;
        float messageAge = 1e9f;
        // the frame rate, averaged over half a second
        float fpsTime = 0.f;
        unsigned fpsFrames = 0;
        ui::graph::Stage::ViewId fpsView = 0; // the frame rate in the corner (assets/screens/fps.xml)
        bool fpsShown = true;
        bool luaSet = false;

        [[nodiscard]] sf::Vector2f windowSize() const;
        // what every item's card has
        [[nodiscard]] sol::table cardModel(sol::state_view lua, const inventory::ItemInfo& info, const sf::Sprite* icon);

        // the see-through full-screen window the views are drawn in
        bool beginLayer(const char* name);
    };
}

#endif //METEORSHIP_UI_H
