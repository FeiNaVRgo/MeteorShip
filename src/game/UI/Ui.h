#ifndef METEORSHIP_UI_H
#define METEORSHIP_UI_H

// Everything on screen that isn't the game world: the one place the game's UI lives.
//
// Game owns the Ui: it feeds it the window's events (handle), lets the current scene draw
// its screens with it, then calls endFrame, which adds the console and the frame rate and
// draws it all. Ui owns Nuklear, the fonts and pictures (UiToolkit), the look ("pixel holo",
// UiDraw.h) and the console.
//
// Every screen is a view; Ui.cpp keeps the console (F12, an engine tool) and the layer the
// views are drawn in. UiHudData.cpp writes the HUD's and item cards' models.
//
// Ui is also the stage the views are shown on (UI_SCREENS.md): screens made of a view file
// and a Lua controller, kept in a scene graph (UI/Graph), are shown, fed the mouse and
// drawn by its graph::Stage, with the fonts and pictures of its UiToolkit.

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
#include "engine/UI/Console.h"
#include "engine/UI/NuklearUi.h"
#include "engine/UI/PointerCapture.h"
#include "game/UI/Graph/Stage.h"
#include "game/UI/UiDraw.h"
#include "game/UI/UiToolkit.h"
#include "game/UI/UiViews.h"

namespace sf {
    class Event;
    class RenderWindow;
    class Sprite;
}

namespace ms::inventory {
    struct ItemInfo;
    class Turret;
}

namespace ms::ui {
    class Ui final : public engine::ui::PointerCapture {
    public:
        explicit Ui(sf::RenderWindow& window);
        ~Ui() override;
        Ui(const Ui&) = delete;
        Ui& operator=(const Ui&) = delete;

        // ---- a frame: input, then the scene's screens, then endFrame ----

        void beginInput();
        // every window event (also while the console is open: it types into Nuklear)
        void handle(const sf::Event& event);
        void endInput();
        // before the scene draws; `seconds` since the last frame
        void beginFrame(float seconds);
        // the console (or its error badge) and the frame rate on top, then everything to the window
        void endFrame(sol::state& lua);
        // F12
        void toggleConsole();

        // ---- views: a view file and its Lua controller (UI_SCREENS.md) ----

        // the Lua state the controllers run in (before any view is shown)
        void setLua(sol::state& lua);
        // shows assets/screens/<name>.xml over the views already shown; a scene shows its own
        // when it starts and hides it when it ends
        graph::Stage::ViewId show(std::string_view view);
        void hide(graph::Stage::ViewId view);
        // the table the view's ${bindings} read, for the game to fill (the HUD's readings)
        [[nodiscard]] sol::table model(graph::Stage::ViewId view);
        // F5: every view file and the stylesheet read again, every view made anew
        void reloadScreens();
        // a text field is being typed into: the keyboard is the UI's, not the game's
        [[nodiscard]] bool takesKeyboard() const { return stage->typing(); }
        // where an <ImageView image="name"> finds a sprite by its name (the asset manager's); the
        // UI animates each one it shows (a portrait blinks)
        void setPictures(std::function<const engine::graphics::AnimatedSprite*(std::string_view)> lookup);
        // a number for this picture, the same for the whole game, for a model's <ImageView image="${n}">
        int pictureNumber(const sf::Sprite* sprite);

        // where the node with that fx:id in that view was laid out, if it is shown
        [[nodiscard]] std::optional<sf::FloatRect> nodeBounds(graph::Stage::ViewId view, std::string_view id) const;
        // an item's card for a view's model (item_card.xml, UI_SCREENS.md): its name, kind and
        // the kind's colours, what it does, its numbers, its picture's number, and a turret's spells
        [[nodiscard]] sol::table itemCardModel(sol::state_view lua, const inventory::ItemInfo& info, const sf::Sprite* icon,
                                               const inventory::Turret* turret);

        // ---- a run ----

        // The run's readings (hull, turrets, abilities, wave, score, news; the last message
        // for a few seconds) written into `data`, the table the HUD's layout reads. The HUD
        // itself is assets/screens/hud.xml and scripts/lua/ui/hud.lua.
        void hudData(const CombatHudView& view, const sol::table& data);
        // a line under the HUD ("Moved Spark."), shown for a few seconds
        void showMessage(std::string message);


        // the mouse is over a view, or drags something: the game doesn't fire through it
        [[nodiscard]] bool capturesPointer(sf::Vector2f position) const override;
        bool consumeInteraction() override;

    private:
        sf::RenderWindow& window;
        // the fonts (baked into nuklear's atlas as it is made), the dither and the pictures
        UiToolkit kit;
        engine::ui::NuklearUi nuklear;
        nk_context* ctx = nullptr;
        engine::ui::Console console;
        // the views and their scene graphs
        std::unique_ptr<graph::Stage> stage;
        float frameSeconds = 0.f;
        std::string message;
        float messageAge = 1e9f;
        // the frame rate, averaged over half a second
        float fpsTime = 0.f;
        unsigned fpsFrames = 0;
        graph::Stage::ViewId fpsView = 0; // the frame rate in the corner (assets/screens/fps.xml)

        void applyStyle();
        [[nodiscard]] sf::Vector2f windowSize() const;

        // the see-through full-screen window the views are drawn in
        bool beginLayer(const char* name);
    };
}

#endif //METEORSHIP_UI_H
