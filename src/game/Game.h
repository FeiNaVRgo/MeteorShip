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
#include "game/BTNodes/BehaviorTreeRegistry.h"
#include "game/Content/ActionTable.h"
#include "game/Content/Look.h"
#include "engine/Events/EventBus.h"
#include "engine/Graphics/GpuChoice.h"
#include "engine/Graphics/RenderPipeline.h"
#include "game/SceneLogic/SceneManager.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"
#include "engine/UI/Console.h"
#include "engine/UI/FpsOverlay.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/SaveState/SavePath.h"
#include "engine/Utility/SaveState/Settings/Settings.h"

struct nk_context;
struct nk_font_atlas;

namespace ms {
    class Game {
        engine::utility::SaveDirs saveDirs;
        engine::utility::Settings settings;
        // which GPU draws, chosen before the window (and with it OpenGL) exists; its
        // summary is logged once the log is open
        engine::graphics::GpuSetup gpuSetup;
        // The Lua state must stay declared above everything that stores Lua objects
        // (worlds and their projectiles, event handlers, assets, BT nodes). Members are
        // destroyed in reverse order, so those are gone before the state closes.
        engine::scripting::ScriptManager scripts;
        engine::WorldBox worldBox;
        sf::RenderWindow mainWindow;
        engine::EventBus events;
        engine::utility::AssetManager assetManager;
        // owns render textures, so it must go before the window closes (declared after it)
        engine::graphics::RenderPipeline renderPipeline;
        // assets/effects/actions.json: what each game action shows (see SHADERS.md)
        std::shared_ptr<const content::ActionTable> actions;
        // assets/effects/look.json: colours, sun, permanent post effects
        content::Look look;
        std::vector<int> postEffectIds;
        engine::audio::AudioManager audio;
        scene_logic::SceneManager sceneManager;
        engine::systems::OpenCLCollisionDetector collisionDetector;
        nk_context* ctx = nullptr;
        nk_font_atlas* atlas = nullptr;
        bt_nodes::BehaviorTreeRegistry behaviorTrees;
        engine::ui::Console console;
        engine::ui::FpsOverlay fps;
        std::vector<boost::signals2::scoped_connection> windowConnections;
        bool closeRequested = false;
        std::string renderer;

        void initGraphics();
        void subscribeToWindowEvents();
        void runLoop();
        // one frame: input, simulation, UI, present
        void frame(sf::Time elapsed);

    public:
        // behind the starfield, and the window's clear colour in the menus
        // static constexpr sf::Color BackgroundColor{25, 45, 61};
        static constexpr sf::Color BackgroundColor{0, 0, 0};

        Game();
        ~Game();
        Game(const Game&) = delete;
        Game& operator=(const Game&) = delete;

        sf::RenderWindow& getMainWindow() { return mainWindow; }
        [[nodiscard]] std::shared_ptr<engine::World> getCurrentWorld() const {
            auto* currentScene = sceneManager.getCurrentScene();
            return currentScene ? currentScene->getWorld() : nullptr;
        }
        // the loop stops after the current frame
        void requestClose() { closeRequested = true; }

        engine::utility::AssetManager& getAssetManager() { return assetManager; }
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
        engine::audio::AudioManager& getAudio() { return audio; }
        engine::utility::Settings& getSettings() { return settings; }
        // the GPU OpenGL draws on, as its driver names it (GL_RENDERER)
        [[nodiscard]] const std::string& getRenderer() const { return renderer; }
        // the GPUs OpenGL could draw on, fastest first, and the one picked at start
        [[nodiscard]] const engine::graphics::GpuSetup& getGpuSetup() const { return gpuSetup; }
        // folders under the save directory; all paths are empty if none could be made
        [[nodiscard]] const engine::utility::SaveDirs& getSaveDirs() const { return saveDirs; }
        engine::EventBus& getEvents() { return events; }
        scene_logic::SceneManager& getSceneManager() { return sceneManager; }
        engine::systems::OpenCLCollisionDetector& getCollisionDetector() { return collisionDetector; }
        bt_nodes::BehaviorTreeRegistry& getBehaviorTrees() { return behaviorTrees; }
        engine::scripting::ScriptManager& getScripts() { return scripts; }

        // F5: runs every loaded script again, re-reads behavior tree files on the next
        // spawn, recompiles the shaders and re-reads assets/effects/actions.json
        void reloadScripts();

        void update(const sf::Time& elapsed) const;
        void handleEvents();

        // runs the main loop; anything thrown out of it is logged instead of terminating
        void run();
    };
} // ms

#endif //METEORSHIP_GAME_H
