#ifndef METEORSHIP_GAME_H
#define METEORSHIP_GAME_H

// MeteorShip on the engine's App (engine/App/App.h), which makes the window, the
// subsystems and the scenes and runs the main loop. The game adds its UI, the effects and
// look, the content catalog, the save files, the next run's setup and its behavior tree
// nodes, and fills in App's hooks: F12 and the console, the UI's input and frame,
// scripts/lua/main.lua at start, and what F5 reloads besides scripts and shaders.

#include <memory>
#include <string>
#include <vector>

#include <SFML/Graphics.hpp>

#include "engine/App/App.h"
#include "engine/Behavior/BehaviorTreeRegistry.h"
#include "engine/Input/Bindings.h"
#include "engine/Input/LuaLayers.h"
#include "game/Content/ActionTable.h"
#include "game/Content/Look.h"
#include "game/Run/RunSetup.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/SettingsData.h"

namespace ms::content {
    class Catalog;
}

namespace ms::screens {
    class Ui;
}

namespace ms {
    using GameApp = engine::app::App<saves::SettingsData>;

    // what MeteorShip tells the engine's App about itself (main.cpp's Steam check uses it too)
    [[nodiscard]] engine::app::AppInfo<saves::SettingsData> appInfo();

    class Game : public GameApp {
        // Members are made top to bottom, after everything of the App, and destroyed bottom
        // to top, before it (the scenes go first of all: see ~Game).
        // everything on screen that isn't the world: menus, HUD, console
        std::unique_ptr<screens::Ui> ui;
        // assets/effects/actions.json: what each game action shows (see SHADERS.md)
        std::shared_ptr<const content::ActionTable> actions;
        // assets/effects/look.json: colours, sun, permanent post effects
        content::Look look;
        // the look's post effects running in the render pipeline
        std::vector<int> postEffectIds;
        // every spell, turret, enemy, loot table...: loaded once, when the game starts
        // (after the assets, which it holds things from, and before the scenes)
        std::unique_ptr<content::Catalog> catalog;
        // the five save files and their run slots
        saves::Profiles profiles;
        // what the menus chose for the next run (save file, slot, pilot)
        run::RunSetup runSetup;
        // every enemy's tree comes from here, with the game's nodes (Enemies/Behavior/Nodes.h)
        engine::behavior::BehaviorTreeRegistry behaviorTrees;
        // the player's keys and buttons (game/Ship/Controls.h), kept in the settings
        engine::input::ActionMap controls;
        // the window coming to the front or going behind (the volume follows it)
        boost::signals2::scoped_connection focusLost;
        boost::signals2::scoped_connection focusGained;
        // layers scripts added (input.add_layer), dropped when the scripts run again
        engine::input::LuaLayers luaLayers;

        // reads actions.json and look.json and applies the look
        void loadEffects();

    protected:
        // scripts/lua/main.lua; a broken one is logged and the game runs without it
        void start() override;
        // F5: behavior tree files are read again on the next spawn and the scripts' effect
        // listeners dropped; afterwards the effects and the screens are read again
        void beforeReload() override;
        void afterReload() override;
        // the window's events go through the input stack (the console's layer on top, then
        // the views', then a scene's); these bracket them for Nuklear and the views
        void beginInput() override;
        void endInput() override;
        void beginFrame(float seconds) override;
        void endFrame() override;
        // the action table, the controls and the gameplay settings, which systems find
        // through every world
        void provideServices(engine::World& world) override;
        // fullscreen switched: the UI's OpenGL objects for the new window
        void windowRecreated() override;

    public:
        Game();
        ~Game() override;

        // the one UI: scenes draw their screens with it
        screens::Ui& getUi() { return *ui; }
        run::RunSetup& getRunSetup() { return runSetup; }
        saves::Profiles& getProfiles() { return profiles; }
        [[nodiscard]] const content::Catalog& getCatalog() const { return *catalog; }
        engine::behavior::BehaviorTreeRegistry& getBehaviorTrees() { return behaviorTrees; }
        [[nodiscard]] const std::shared_ptr<const content::ActionTable>& getActions() const { return actions; }
        // assets/effects/look.json as loaded (the pickups' looks; the rest is in the render pipeline)
        [[nodiscard]] const content::Look& getLook() const { return look; }
        // the look with the player's graphics settings on top -> the render pipeline
        void applyGraphicsSettings();
        // the volume, silent while the window is in the background if the player asked
        void applyAudioSettings();
        // the frame rate in the corner shown or not, as the settings say
        void applyDisplaySettings();
        // the player's keys and buttons for the ship and the run (game/Ship/Controls.h)
        engine::input::ActionMap& getControls() { return controls; }
        // the layers scripts add, for the Lua bindings
        engine::input::LuaLayers& getLuaLayers() { return luaLayers; }
        // re-reads actions.json and look.json, applies the look and restarts its post
        // effects (F5, and effects.reload() in Lua)
        void reloadEffects();
        // (re)starts the look's permanent screen effects; the main scene calls it per run
        void startPostEffects();
    };
} // ms

#endif //METEORSHIP_GAME_H
