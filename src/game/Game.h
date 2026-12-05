#ifndef METEORSHIP_GAME_H
#define METEORSHIP_GAME_H

// Owns the window, the subsystems (scripts, assets, audio, behavior trees, collision
// backend) and the scenes, and runs the main loop.

#include <memory>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/Graphics.hpp>

#include "Audio/AudioManager.h"
#include "BTNodes/BehaviorTreeRegistry.h"
#include "Content/ActionTable.h"
#include "Content/Look.h"
#include "Events/EventBus.h"
#include "Graphics/RenderPipeline.h"
#include "SceneLogic/SceneManager.h"
#include "Scripting/ScriptManager.h"
#include "Systems/Physics/OpenCLCollisionDetector.h"
#include "UI/Console.h"
#include "UI/FpsOverlay.h"
#include "Utility/AssetManager.h"
#include "Utility/SaveState/SavePath.h"
#include "Utility/SaveState/Settings/Settings.h"

struct nk_context;
struct nk_font_atlas;

namespace ms {
    class Game {
        utility::SaveDirs saveDirs;
        utility::Settings settings;
        // The Lua state must stay declared above everything that stores Lua objects
        // (worlds and their projectiles, event handlers, assets, BT nodes). Members are
        // destroyed in reverse order, so those are gone before the state closes.
        scripting::ScriptManager scripts;
        WorldBox worldBox;
        sf::RenderWindow mainWindow;
        EventBus events;
        utility::AssetManager assetManager;
        // owns render textures, so it must go before the window closes (declared after it)
        graphics::RenderPipeline renderPipeline;
        // assets/effects/actions.json: what each game action shows (see SHADERS.md)
        std::shared_ptr<const content::ActionTable> actions;
        // assets/effects/look.json: colours, sun, permanent post effects
        content::Look look;
        std::vector<int> postEffectIds;
        audio::AudioManager audio;
        scene_logic::SceneManager sceneManager;
        systems::OpenCLCollisionDetector collisionDetector;
        nk_context* ctx = nullptr;
        nk_font_atlas* atlas = nullptr;
        bt_nodes::BehaviorTreeRegistry behaviorTrees;
        ui::Console console;
        ui::FpsOverlay fps;
        std::vector<boost::signals2::scoped_connection> windowConnections;
        bool closeRequested = false;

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
        [[nodiscard]] std::shared_ptr<World> getCurrentWorld() const {
            auto* currentScene = sceneManager.getCurrentScene();
            return currentScene ? currentScene->getWorld() : nullptr;
        }
        // the loop stops after the current frame
        void requestClose() { closeRequested = true; }

        utility::AssetManager& getAssetManager() { return assetManager; }
        graphics::RenderPipeline& getRenderPipeline() { return renderPipeline; }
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
        audio::AudioManager& getAudio() { return audio; }
        utility::Settings& getSettings() { return settings; }
        // folders under the save directory; all paths are empty if none could be made
        [[nodiscard]] const utility::SaveDirs& getSaveDirs() const { return saveDirs; }
        EventBus& getEvents() { return events; }
        scene_logic::SceneManager& getSceneManager() { return sceneManager; }
        systems::OpenCLCollisionDetector& getCollisionDetector() { return collisionDetector; }
        bt_nodes::BehaviorTreeRegistry& getBehaviorTrees() { return behaviorTrees; }
        scripting::ScriptManager& getScripts() { return scripts; }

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
