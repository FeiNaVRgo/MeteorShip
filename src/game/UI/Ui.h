#ifndef METEORSHIP_UI_H
#define METEORSHIP_UI_H

// Everything on screen that isn't the game world: the one place the game's UI lives.
//
// Game owns the Ui: it feeds it the window's events (handle), lets the current scene draw
// its screens with it, then calls endFrame, which adds the console and the frame rate and
// draws it all. A scene never draws: it hands Ui plain data (UiViews.h) and gets back what
// the player pressed. Ui owns Nuklear and its fonts, the look ("pixel holo", UiDraw.h), the
// console and the drag and drop of the loadout.
//
// The screens are split over a few files by where they show: Ui.cpp (frames, fonts,
// building blocks, console), UiHud.cpp (the run's HUD, cards, shop, pause), UiLoadout.cpp
// (the TAB loadout and its mouse handling), UiRecords.cpp (the stats screens) and UiDebug.cpp (F1).
//
// Ui is also the stage the views are shown on (UI_SCREENS.md): screens made of a view file
// and a Lua controller, kept in a scene graph (UI/Graph), are shown, fed the mouse and
// drawn by its graph::Stage, with Ui's fonts and pictures (it is their graph::Toolkit).

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>
#include <sol/forward.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "engine/UI/Console.h"
#include "engine/UI/NuklearUi.h"
#include "engine/UI/PointerCapture.h"
#include "game/UI/Graph/Stage.h"
#include "game/UI/Graph/Toolkit.h"
#include "game/UI/UiDraw.h"
#include "game/UI/UiViews.h"

namespace sf {
    class Event;
    class RenderWindow;
    class Sprite;
}

namespace ms::inventory {
    struct ItemInfo;
}

namespace ms::ui {
    class Ui final : public engine::ui::PointerCapture, public graph::Toolkit {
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

        // graph::Toolkit: the fonts and pictures the views draw with
        [[nodiscard]] const draw::Font& font(graph::FontId id) const override;
        [[nodiscard]] const sf::Sprite* picture(const std::variant<int, std::string>& image) const override;
        [[nodiscard]] struct nk_image dither() const override;

        // ---- menus: each returns what was pressed this frame ----

        // a save file's record (UiRecords.cpp)
        RecordChoice record(const RecordView& view);

        // ---- a run ----

        // The run's readings (hull, turrets, abilities, wave, score, news; the last message
        // for a few seconds) written into `data`, the table the HUD's layout reads. The HUD
        // itself is assets/screens/hud.xml and scripts/lua/ui/hud.lua.
        void hudData(const CombatHudView& view, const sol::table& data);
        // the TAB loadout (call every frame, open or not); returns what was dragged out of it
        // and let go away from it since the last call, for the scene to throw into space
        std::vector<ThrowRequest> loadout(const LoadoutView& view);
        void pickupPrompt(const PickupPromptView& view);
        std::optional<ShopChoice> shop(const ShopView& view);
        // where the shop goes, so the loadout keeps out of its clicks
        [[nodiscard]] sf::FloatRect shopBounds() const;
        RunMenuChoice runMenu(const RunMenuView& view);
        // the ship was lost: the run tallied up, then RESTART / MAIN MENU (UiRecords.cpp)
        RunReportResult runReport(const RunReportView& view);
        // a line under the HUD ("Moved Spark."), shown for a few seconds
        void showMessage(std::string message);

        // F1: the chunk tags (behind everything), the numbers and the chunk map
        void debugOverlay(const DebugView& numbers, std::span<const ChunkLabel> labels, const ChunkMapView& map);

        // the mouse is over the loadout or the shop: the game doesn't fire through it
        [[nodiscard]] bool capturesPointer(sf::Vector2f position) const override;
        bool consumeInteraction() override;

    private:
        struct Fonts {
            draw::Font body;        // Pixelify Sans: sentences
            draw::Font small;       // Pixelify Sans, smaller: card text, hints
            draw::Font label;       // Silkscreen: small capitals
            draw::Font labelBold;   // Silkscreen Bold: buttons, keys
            draw::Font number;      // Jersey 10: numbers, names
            draw::Font numberLarge; // Jersey 10 at twice the size
            draw::Font title;       // Jersey 10 at three times the size
            draw::Font mono;        // Nuklear's own: console and F1 columns
        };

        enum class Look { Glass, Solid, None };
        enum class ButtonStyle { Primary, Secondary, Danger, Tab, TabActive };

        // the loadout's drag and drop, from the window's mouse events
        struct SlotHit {
            inventory::SlotAddress address;
            sf::FloatRect rect;
        };
        struct Drag {
            inventory::SlotAddress source;
            sf::Vector2f pressedAt;
            bool moving = false;
        };
        struct LoadoutState {
            inventory::Inventory* inventory = nullptr; // the one shown last frame
            bool shown = false;   // open last frame
            bool enabled = false;
            std::optional<sf::FloatRect> blocker;
            sf::FloatRect panel;
            std::vector<SlotHit> slots;                              // where they were drawn
            std::vector<std::pair<std::size_t, sf::FloatRect>> aims; // turret A/M tags
            std::optional<sf::Vector2f> pointer;
            std::optional<Drag> drag;
            bool interactionPending = false;
            std::vector<ThrowRequest> throws;
            // spell kinds by spell, worked out once per inventory version
            std::uint64_t kindsVersion = ~std::uint64_t{0};
            std::unordered_map<const void*, draw::Kind> kinds;
        };

        sf::RenderWindow& window;
        Fonts fonts;
        // fonts added to the atlas, finished (ascent) once it is baked
        std::vector<std::pair<draw::Font*, nk_font*>> baking;
        engine::ui::NuklearUi nuklear;
        nk_context* ctx = nullptr;
        sf::Texture ditherTexture;
        engine::ui::Console console;
        // the views and their scene graphs
        std::unique_ptr<graph::Stage> stage;
        float frameSeconds = 0.f;
        // pictures handed to the views' models by number (pictureNumber), and the sprites found
        // by name, each animated once a frame
        std::vector<const sf::Sprite*> screenSprites;
        std::unordered_map<const sf::Sprite*, int> pictureNumbers;
        std::function<const engine::graphics::AnimatedSprite*(std::string_view)> pictureLookup;
        mutable std::map<std::string, engine::graphics::AnimatedSprite, std::less<>> namedPictures;
        LoadoutState loadoutState;
        std::size_t shopOffers = 4; // rows the shop showed last, for its size
        std::string message;
        float messageAge = 1e9f;
        float time = 0.f;
        // the frame rate, averaged over half a second
        float fpsTime = 0.f;
        unsigned fpsFrames = 0;
        std::string fpsText = "-- FPS";

        void addFonts(nk_font_atlas& atlas);
        void applyStyle();
        [[nodiscard]] sf::Vector2f windowSize() const;

        // ---- building blocks (Ui.cpp) ----
        // a Nuklear window drawn in the look; false when it is collapsed or hidden (call
        // endPanel either way)
        bool beginPanel(const char* name, struct nk_rect bounds, Look look, nk_flags flags = 0);
        void endPanel();
        // a see-through full-screen window that takes no input, for drawing on
        bool beginLayer(const char* name, bool background = false);
        // the canvas of the window being built
        [[nodiscard]] nk_command_buffer* canvas() const;
        // the next cell of the current layout row, and whether the mouse may use it
        struct Cell {
            struct nk_rect rect{};
            bool valid = false;
            bool input = false;
        };
        Cell cell();
        void label(std::string_view text, const draw::Font& font, nk_color color, draw::Align align = draw::Align::Left);
        void wrapped(std::string_view text, const draw::Font& font, nk_color color, float width);
        bool button(std::string_view text, ButtonStyle style = ButtonStyle::Primary, bool enabled = true);
        // a button at `area` outside the layout; `input` false draws it without taking clicks
        bool drawButton(struct nk_rect area, std::string_view text, ButtonStyle style, bool enabled, bool input);
        // `count` empty cells (nk_spacing would start a new row when it fills the last one)
        void skip(int count = 1);
        void heading(std::string_view text);
        void rule();
        void spacer(float height);
        // the hovered window's input is ours; false while another window is on top of it
        [[nodiscard]] bool hovering(struct nk_rect area) const;

        // ---- the stats screens' frames (UiRecords.cpp) ----
        // a framed part of a screen with its title (and a note on the right) along the top
        void section(struct nk_rect area, std::string_view title, std::string_view note = {});

        // ---- the stats screens' parts (UiRecords.cpp) ----
        // an enemy kind or a cause of death in `box`; `dark` shows it as an unknown shape
        void statIcon(const StatIcon& icon, struct nk_rect box, bool dark = false);
        // `count` tally marks from (x, top), `height` tall, in groups of five (four strokes
        // and one across them), wrapping onto new lines `lineGap` apart past `right`; returns
        // how many fit before `bottom`
        int tallyMarks(float x, float top, float right, float bottom, float height, float lineGap, int count, nk_color color);
        // how many marks tallyMarks fits in that space
        [[nodiscard]] static int tallyCapacity(float width, float height, float markHeight, float lineGap);

        // ---- cards (UiHud.cpp) ----
        // an item's card at `position` (kept on screen), in front of the other windows
        void itemCard(const char* name, sf::Vector2f position, const inventory::ItemInfo& info, const sf::Sprite* icon,
                      const inventory::Turret* turret);
        [[nodiscard]] float itemCardHeight(const inventory::ItemInfo& info, const inventory::Turret* turret) const;
        [[nodiscard]] draw::Kind kindOf(const inventory::Spell& spell);

        // ---- the loadout (UiLoadout.cpp) ----
        void pointerPressed(sf::Vector2f position);
        void pointerMoved(sf::Vector2f position);
        void pointerReleased(sf::Vector2f position);
        [[nodiscard]] std::optional<inventory::SlotAddress> slotAt(sf::Vector2f point) const;
        [[nodiscard]] std::optional<std::size_t> aimTagAt(sf::Vector2f point) const;
        [[nodiscard]] bool dragging() const { return loadoutState.drag && loadoutState.drag->moving; }
        void drawSlot(nk_command_buffer* canvas, struct nk_rect box, const inventory::SlotAddress& address,
                      const inventory::Inventory& inventory, std::optional<inventory::SlotAddress> hovered,
                      std::optional<inventory::SlotAddress> target);
    };
}

#endif //METEORSHIP_UI_H
