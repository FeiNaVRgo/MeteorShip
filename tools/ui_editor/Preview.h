#ifndef METEORSHIP_UI_EDITOR_PREVIEW_H
#define METEORSHIP_UI_EDITOR_PREVIEW_H

// The view being edited, shown as the game shows it: the ui library's stage (ui::graph::Stage)
// with the game's look (ui::Look, assets/screens/look.json), stylesheet and the view's Lua
// controller, drawn by Nuklear into a texture the editor's panels show.
//
// The controllers run in a Lua state of the preview's own. What they would ask of the game
// (saves, pilots, run, settings, a scene change...) is answered by stand-ins:
// tools/ui_editor/samples/stubs.lua, then the view's sample, samples/<view>.lua, which
// returns what the game would write into the view's model:
//
//   return {
//       model = { wave = 3, scrap = 140 },        -- copied into self.model before the view is made
//       update = function(model, dt, w, h) end,   -- every frame, as the run scene writes the HUD's readings
//       beneath = { "hud" },                      -- views shown under it, each with its own sample
//   }
//
// Stand-ins note what was asked (editor.note), and the editor lists it.

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/System/Vector2.hpp>
#include <sol/forward.hpp>

#include "engine/Assets/AssetManager.h"
#include "ui/Graph/Node.h"
#include "ui/Look.h"
#include "ui/Nuklear/NuklearUi.h"

namespace sf {
    class RenderWindow;
}

namespace ms::ui_editor {
    class Preview {
    public:
        explicit Preview(sf::RenderWindow& window);
        ~Preview();
        Preview(const Preview&) = delete;
        Preview& operator=(const Preview&) = delete;

        // shows this view (and what its sample puts under it), its controller made anew; `text` is
        // its file's text as the editor has it (it may not be saved)
        void show(const std::string& view, std::string text);
        // the edited text changed: the view is made anew from it
        void setText(std::string text);
        // the view and its controller made anew, with a fresh sample
        void restart();
        // F5: the Lua (stand-ins, controllers, samples) run again from their files, and the view made anew
        void reloadScripts();
        // Lua files changed since the last check (once a second): reloadScripts
        void pollScripts(float seconds);

        // a frame at this size: the sample's update, the controllers' handlers, the stage's pulse,
        // drawn into the texture
        void frame(float seconds, sf::Vector2u size);
        // the texture it was drawn into (OpenGL's name), and its size
        [[nodiscard]] unsigned texture() const { return colorTexture; }
        [[nodiscard]] sf::Vector2u size() const { return textureSize; }

        // the shown view's nodes as last laid out; nullptr while it can't be made
        [[nodiscard]] const ui::graph::Node* root() const;
        // what its bindings read
        [[nodiscard]] sol::table model() const;
        // its controller's name and the functions it has (for onAction="#...")
        [[nodiscard]] std::string controllerName() const { return controller; }
        [[nodiscard]] std::vector<std::string> controllerFunctions() const;
        // where its controller and sample are (they may not exist)
        [[nodiscard]] std::filesystem::path controllerFile() const;
        [[nodiscard]] std::filesystem::path sampleFile() const;
        [[nodiscard]] bool hasSample() const { return sampled; }

        // what the stand-ins were asked ("run.buy(2)"), newest last
        [[nodiscard]] const std::vector<std::string>& notes() const { return noted; }
        void clearNotes() { noted.clear(); }

        // ---- the mouse and keys, in the preview's pixels (using the view, not editing it) ----
        void pointerMoved(sf::Vector2f position);
        void pointerPressed(sf::Vector2f position);
        void pointerReleased(sf::Vector2f position);
        void pointerLeft();
        void wheel(sf::Vector2f position, float delta);
        void textEntered(char32_t letter);
        void keyPressed(std::string_view name);
        [[nodiscard]] bool typing() const;

    private:
        // the Lua state, the stage and the views shown on it, made and remade together
        // (reloadScripts): the stage and the views hold the state's objects
        struct Live;

        sf::RenderWindow& window;
        ui::Look look;
        ui::nuklear::NuklearUi nuklear;
        engine::assets::AssetManager assets;
        std::unique_ptr<Live> live;

        std::string name;       // the view shown
        std::string controller; // its controller's name
        std::string viewText;
        bool sampled = false;
        std::vector<std::string> noted;
        float sinceScriptCheck = 0.f;
        std::filesystem::file_time_type scriptsWritten{};

        unsigned frameBuffer = 0;
        unsigned colorTexture = 0;
        sf::Vector2u textureSize{0, 0};

        void makeLua();
        // stubs.lua, then the view's sample: the sample's table, or nil
        sol::object runSample(const std::string& view);
        void showAll();
        void hideAll();
        void resize(sf::Vector2u size);
        [[nodiscard]] std::filesystem::file_time_type newestScript() const;
    };
}

#endif //METEORSHIP_UI_EDITOR_PREVIEW_H
