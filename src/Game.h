//
// Created by iformat on 6/2/26.
//

#ifndef METEORSHIP_GAME_H
#define METEORSHIP_GAME_H

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <behaviortree_cpp/blackboard.h>
#include <behaviortree_cpp/bt_factory.h>
#include <SFML/Graphics.hpp>
#include <sol/state.hpp>

#include "Audio/AudioManager.h"
#include "Events/EventHandling.h"
#include "Utility/AssetManager.h"
#include "Utility/LuaScripts.h"
#include "SceneLogic/SceneManager.h"
#include "SceneLogic/Scenes/SceneMain.h"
#include "Systems/Physics/OpenCLCollisionDetector.h"
#include "UI/Console.h"
#include "Utility/SaveState/SavePath.h"
#include "Utility/SaveState/Settings/Settings.h"
#include "Utility/SaveState/SaveState.h"

struct nk_context;
struct nk_font_atlas;

namespace ms {
    class Game {
        utility::SaveDirs save_dir_;
        utility::savestate::SaveState st;
        utility::Settings settings;
        // The Lua state must stay declared above everything that stores Lua objects
        // (worlds and their projectiles, event handlers, assets, BT nodes). Members are
        // destroyed in reverse order, so those are gone before the state closes.
        sol::state lua;
        WorldBox worldBox;
        sf::ContextSettings sfml_ctx_settings;
        sf::RenderWindow mainWindow;
        utility::EventHandling eventHandler;
        utility::AssetManager assetManager;
        audio::AudioManager audio;
        scene_logic::SceneManager sceneManager;
        systems::OpenCLCollisionDetector collisionDetector;
        nk_context *ctx;
        nk_font_atlas *atlas;
        BT::Blackboard::Ptr globalBlackboard;
        BT::BehaviorTreeFactory factory;
        // every script that has been run, by its normalized path, and in load order
        // (F5 reloads them in the same order). These hold Lua objects, so they
        // stay below the Lua state.
        std::unordered_map<std::string, std::shared_ptr<scripting::LoadedScript>> scripts;
        std::vector<std::shared_ptr<scripting::LoadedScript>> scriptLoadOrder;
        // scripts that failed to load, with the error; not retried (and so not read
        // from disk again every tick) until F5
        std::unordered_map<std::string, std::string> failedScripts;
        // functions looked up without a script fall back to the shared globals
        std::shared_ptr<scripting::LoadedScript> globalScope;
        // require()d modules by name; cleared by F5
        std::unordered_map<std::string, sol::object> modules;
        std::unordered_set<std::string> modulesLoading;
        // behavior tree file -> the ID of its main tree, registered with the factory once
        std::unordered_map<std::string, std::string> behaviorTreeIds;
        bool closeRequested = false;
        ui::Console console;

    public:
        Game();
        ~Game();
        Game(const Game&) = delete;
        Game& operator=(const Game&) = delete;

        sf::RenderWindow &getMainWindow();
        [[nodiscard]] std::shared_ptr<World> getCurrentWorld() const {
            auto* currentScene = sceneManager.getCurrentScene();
            return currentScene ? currentScene->getWorld() : nullptr;
        }
        void requestClose() { closeRequested = true; }

        utility::AssetManager &getAssetManager() { return assetManager; }
        audio::AudioManager &getAudio() { return audio; }
        utility::Settings &getSettings() { return settings; }
        // folders under the save directory; all paths are empty if none could be made
        [[nodiscard]] const utility::SaveDirs &getSaveDirs() const { return save_dir_; }
        utility::EventHandling &getEventHandler() { return eventHandler; }
        BT::Blackboard::Ptr getGlobalBlackboard() { return globalBlackboard; }
        scene_logic::SceneManager &getSceneManager() { return sceneManager; }
        systems::OpenCLCollisionDetector &getCollisionDetector() { return collisionDetector; }
        BT::BehaviorTreeFactory &getBehaviorTreeFactory() { return factory; }
        sol::state& getLuaState() { return lua; }
        // Runs a script (a path relative to the data folder) into its own environment,
        // once. Later calls return the same script without touching the disk.
        // Throws std::runtime_error if the script is missing or fails.
        std::shared_ptr<scripting::LoadedScript> loadLuaScript(const std::string& path);
        // A function defined by a script, or by the shared globals when scriptPath is
        // empty. Loads the script if needed (and throws if that fails); check
        // defined() on the result to see whether the function exists.
        scripting::LuaFunctionRef luaFunction(const std::string& scriptPath, const std::string& name);
        // F5: runs every loaded script again. A script that fails keeps its old version.
        void reloadLuaScripts();
        // Parses a behavior tree file the first time it is asked for and registers its
        // trees with the factory; returns the ID to pass to factory.createTree (L11).
        const std::string& getBehaviorTreeId(const std::string& path);

        void update(sf::Time const &elapsed) const;

        void handleEvents();

        // runs the main loop; anything thrown out of it is logged instead of terminating
        void run();

    private:
        void runLoop();
        void setUpLuaSandbox();
        // runs the script's file into a fresh environment and swaps it in on success
        void runScript(scripting::LoadedScript& script);
        // require("name"): scripts/lua/name.lua (dots become folders), run once
        sol::object requireModule(const std::string& name);
    };
} // ms

#endif //METEORSHIP_GAME_H
