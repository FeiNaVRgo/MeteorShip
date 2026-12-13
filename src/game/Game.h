#ifndef METEORSHIP_GAME_H
#define METEORSHIP_GAME_H

// Owns the window, the subsystems (scripts, assets, audio, behavior trees, collision
// backend) and the scenes, and runs the main loop.

#include <memory>
#include <string>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/Graphics.hpp>

#include "engine/Audio/AudioManager.h"
#include "engine/Events/EventBus.h"
#include "engine/Graphics/GpuChoice.h"
#include "engine/Graphics/OpenGl.h"
#include "engine/Graphics/RenderPipeline.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/SaveState/SavePath.h"
#include "engine/Utility/SaveState/Settings/Settings.h"
#include "game/BTNodes/BehaviorTreeRegistry.h"
#include "game/Content/ActionTable.h"
#include "game/Content/Look.h"
#include "game/SceneLogic/RunSetup.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/SceneManager.h"

namespace ms::scene_logic {
    class Catalog;
}

namespace ms::screens {
    class Ui;
}

namespace ms::engine::platform {
    class Steam;
}

namespace ms {
    class Game {
        // Members are made top to bottom and destroyed bottom to top; the comments say
        // where that order matters.

        // game.log is opened in its logs folder before anything else is made
        engine::utility::SaveDirs saveDirs;
        engine::utility::Settings settings;
        // Steam, when the game runs with it (does nothing without); started before the
        // window so its overlay can hook into OpenGL, shut down after the window is gone
        std::unique_ptr<engine::platform::Steam> steam;
        // which GPU draws, chosen before the window: OpenGL settles on a GPU when its
        // first context is made
        engine::graphics::GpuSetup gpuSetup;
        // The Lua state must stay declared above everything that stores Lua objects
        // (worlds and their projectiles, event handlers, assets, BT nodes), so those are
        // gone before the state closes.
        engine::scripting::ScriptManager scripts;
        engine::WorldBox worldBox;
        sf::RenderWindow mainWindow;
        // OpenGL's functions, loaded from the window's context before anything draws
        engine::graphics::OpenGlInfo openGl;
        // everything on screen that isn't the world: menus, HUD, console (made after
        // OpenGL is loaded, gone before the window closes)
        std::unique_ptr<screens::Ui> ui;
        engine::EventBus events;
        engine::utility::AssetManager assetManager;
        // owns render textures, so it must go before the window closes (declared after it)
        engine::graphics::RenderPipeline renderPipeline;
        // assets/effects/actions.json: what each game action shows (see SHADERS.md)
        std::shared_ptr<const content::ActionTable> actions;
        // assets/effects/look.json: colours, sun, permanent post effects
        content::Look look;
        // the look's post effects running in the render pipeline
        std::vector<int> postEffectIds;
        engine::audio::AudioManager audio;
        // every spell, turret, enemy, loot table...: loaded once, when the game starts
        // (before the scenes, which keep references to it, and after the Lua state and
        // the assets, which it holds things from)
        std::unique_ptr<scene_logic::Catalog> catalog;
        // the five save files and their run slots
        scene_logic::saves::Profiles profiles;
        // what the menus chose for the next run (save file, slot, pilot)
        scene_logic::RunSetup runSetup;
        scene_logic::SceneManager sceneManager;
        engine::systems::OpenCLCollisionDetector collisionDetector;
        bt_nodes::BehaviorTreeRegistry behaviorTrees;
        std::vector<boost::signals2::scoped_connection> windowConnections;
        bool closeRequested = false;

        void subscribeToWindowEvents();
        // reads actions.json and look.json and applies the look
        void loadEffects();
        // F5: runs every loaded script again, re-reads behavior tree files on the next
        // spawn, recompiles the shaders and re-reads the effects
        void reloadScripts();
        // F5 and F12 (and Escape while the console is open) work in every scene;
        // true when `event` was one of them
        bool handleGlobalKey(const sf::Event& event);
        // the window's events to the UI, the event bus and the console, then the
        // current world's queued game events to the event bus
        void handleEvents();
        // one frame: simulation, UI, present
        void frame(sf::Time elapsed);

    public:
        Game();
        ~Game();
        Game(const Game&) = delete;
        Game& operator=(const Game&) = delete;

        // runs the main loop; anything thrown out of it is logged instead of terminating
        void run();
        // the loop stops after the current frame
        void requestClose() { closeRequested = true; }

        sf::RenderWindow& getMainWindow() { return mainWindow; }
        // the one UI: scenes draw their screens with it
        screens::Ui& getUi() { return *ui; }
        scene_logic::SceneManager& getSceneManager() { return sceneManager; }
        scene_logic::RunSetup& getRunSetup() { return runSetup; }
        scene_logic::saves::Profiles& getProfiles() { return profiles; }
        // achievements, stats, rich presence, the overlay (all quiet without Steam)
        engine::platform::Steam& getSteam() { return *steam; }
        [[nodiscard]] const scene_logic::Catalog& getCatalog() const { return *catalog; }
        // the current scene's world; nullptr when there is no scene
        [[nodiscard]] std::shared_ptr<engine::World> getCurrentWorld() const {
            auto* currentScene = sceneManager.getCurrentScene();
            return currentScene ? currentScene->getWorld() : nullptr;
        }

        engine::scripting::ScriptManager& getScripts() { return scripts; }
        engine::EventBus& getEvents() { return events; }
        engine::utility::AssetManager& getAssetManager() { return assetManager; }
        engine::audio::AudioManager& getAudio() { return audio; }
        bt_nodes::BehaviorTreeRegistry& getBehaviorTrees() { return behaviorTrees; }
        engine::systems::OpenCLCollisionDetector& getCollisionDetector() { return collisionDetector; }

        engine::utility::Settings& getSettings() { return settings; }
        // folders under the save directory; all paths are empty if none could be made
        [[nodiscard]] const engine::utility::SaveDirs& getSaveDirs() const { return saveDirs; }
        // the GPUs OpenGL could draw on, fastest first, and the one picked at start
        [[nodiscard]] const engine::graphics::GpuSetup& getGpuSetup() const { return gpuSetup; }
        // the GPU OpenGL draws on, as its driver names it (GL_RENDERER)
        [[nodiscard]] const std::string& getRenderer() const { return openGl.renderer; }

        engine::graphics::RenderPipeline& getRenderPipeline() { return renderPipeline; }
        [[nodiscard]] const std::shared_ptr<const content::ActionTable>& getActions() const { return actions; }
        // assets/effects/look.json as loaded (the pickups' looks; the rest is in the render pipeline)
        [[nodiscard]] const content::Look& getLook() const { return look; }
        // the look with the player's graphics settings on top -> the render pipeline
        void applyGraphicsSettings();
        // re-reads actions.json and look.json, applies the look and restarts its post
        // effects (F5, and effects.reload() in Lua)
        void reloadEffects();
        // (re)starts the look's permanent screen effects; the main scene calls it per run
        void startPostEffects();
    };
} // ms

#endif //METEORSHIP_GAME_H
