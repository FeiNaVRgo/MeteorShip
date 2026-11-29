//
// Created by iformat on 6/2/26.
//

#include "Game.h"

#include "Components/Projectile.h"
#include "Components/TurretMountLayout.h"
#include "nuklear_config.h"

#define NK_SFML_GL3_IMPLEMENTATION
#include "nuklear_sfml_gl3.h"

#include <glad/glad.h>
#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/xml_parsing.h>
#include <sol/sol.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string_view>
#include <stdexcept>
#include <string>

#include "BTNodes/IsPlayerVisible.h"
#include "BTNodes/MoveForward.h"
#include "BTNodes/MoveTowards.h"
#include "BTNodes/RotateTowards.h"
#include "BTNodes/LuaBehaviorNode.h"
#include "Components/BehaviorTree.h"
#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Damage.h"
#include "Components/Drawable.h"
#include "Components/Enemy.h"
#include "Components/EnemyWeapons.h"
#include "Components/Health.h"
#include "Components/Hitbox.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "Components/Pickup.h"
#include "Components/Player.h"
#include "Components/Scene.h"
#include "Events/EventDispatcher.h"
#include "SceneLogic/Scenes/SceneMainMenu.h"
#include "SceneLogic/Scenes/SceneSettings.h"
#include "../Bindings/LuaBinding/lua_bindings.h"
#include "Utility/SaveState/SavePath.h"
#include "Utility/DataPath.h"
#include "Utility/Log.h"
#include "Utility/LuaCall.h"
#include "Utility/Random.h"


namespace ms
{
    namespace {
        // Nuklear's vertex and index buffers for one frame of UI
        constexpr int maxVertexBuffer = 512 * 1024;
        constexpr int maxElementBuffer = 128 * 1024;

        // the window size from the settings, kept between 640x360 and the desktop size
        sf::Vector2u windowSize(const utility::SettingsData::Window& window) {
            const auto desktop = sf::VideoMode::getDesktopMode().size;
            const auto clampSide = [](const int wanted, const unsigned minimum, const unsigned maximum) {
                const auto upper = std::max(minimum, maximum);
                return std::clamp(static_cast<unsigned>(std::max(wanted, 0)), minimum, upper);
            };
            return {clampSide(window.width, 640u, desktop.x), clampSide(window.height, 360u, desktop.y)};
        }

        // "fullscreen": true in settings.json opens the window fullscreen at the desktop's
        // resolution; width and height are then ignored (L6)
        sf::VideoMode windowMode(const utility::SettingsData::Window& window) {
            return window.fullscreen ? sf::VideoMode::getDesktopMode() : sf::VideoMode(windowSize(window));
        }

        sf::State windowState(const utility::SettingsData::Window& window) {
            return window.fullscreen ? sf::State::Fullscreen : sf::State::Windowed;
        }
    }

    Game::Game():
                  save_dir_(utility::config_save_dir("MeteorShip").value_or({})),
                  settings(save_dir_.settings / "settings.json"),
                  worldBox(),
                  sfml_ctx_settings(24, 8, 4, 3, 3),
                  mainWindow(windowMode(settings->window), "MeteorShip", sf::Style::Default, windowState(settings->window), sfml_ctx_settings),
                  eventHandler(*this),
                  sceneManager(worldBox.getWorlds()),
                  globalBlackboard(BT::Blackboard::create()) {
        // if no save folder could be made, log next to the working directory instead
        logging::open(save_dir_.logs.empty() ? std::filesystem::path("game.log") : save_dir_.logs / "game.log");
        logging::info("MeteorShip starting, data folder {}", utility::dataRoot().string());
        collisionDetector.setMinimumPairs(
            static_cast<std::size_t>(std::max(0, settings->collision.gpu_min_pairs)));
        collisionDetector.useBackend(settings->collision.backend);

        setUpLuaSandbox();
        scripting::lua_bind(lua, *this);
        globalScope = std::make_shared<scripting::LoadedScript>();
        globalScope->path = "<globals>";
        globalScope->scope = lua.globals();

        {
            //here is where we register all of our nodes for behavior
            bt_nodes::registerLuaBehaviorNodes(factory, *this);
            factory.registerNodeType<bt_nodes::IsPlayerVisible>("IsPlayerVisible");
            factory.registerNodeType<bt_nodes::RotateTowards>("RotateTowards");
            factory.registerNodeType<bt_nodes::MoveForward>("MoveForward");
            factory.registerNodeType<bt_nodes::MoveTowards>("MoveTowards");
#ifndef NDEBUG
            // node models for Groot (debug builds only), in the cache folder
            if (!save_dir_.cache.empty()) {
                std::ofstream out(save_dir_.cache / "models.xml");
                if (out.is_open()) out << BT::writeTreeNodesModelXML(factory);
            }
#endif
        }
        globalBlackboard->set("game_ptr", this);

        //mainWindow.setFramerateLimit(10);
        //mainWindow.setVerticalSyncEnabled(true);
        auto b = mainWindow.setActive(true);

        //necessary for nuklear ui to work
        if(!gladLoadGL()) {
            throw std::runtime_error("Failed to load OpenGL functions (gladLoadGL)");
        }
        glViewport(0, 0, mainWindow.getSize().x, mainWindow.getSize().y);
        ctx = nk_sfml_init(&mainWindow);
        nk_sfml_font_stash_begin(&atlas);
        nk_sfml_font_stash_end();

        assetManager.loadAssets();
        audio.loadSounds(utility::dataPath("assets/sounds"));
        audio.setMasterVolume(static_cast<float>(settings->audio.master_volume));

        sceneManager.addScene<scene_logic::scenes::SceneMain>(*this, "main");
        sceneManager.addScene<scene_logic::scenes::SceneMainMenu>(*this, "main_menu");
        sceneManager.addScene<scene_logic::scenes::SceneSettings>(*this, "settings");

        // component pools are made on first use, so nothing is registered here (L3)

        sceneManager.changeScene("main_menu");
    }

    Game::~Game() {
        // Tear the scene and the worlds down first, while the Lua state, assets and the
        // BT factory are all still alive, so nothing depends on member order alone.
        sceneManager.shutdown();
        worldBox.getWorlds().clear();
        logging::info("MeteorShip shut down");
    }

    sf::RenderWindow& Game::getMainWindow() {
        return mainWindow;
    }

    void Game::update(sf::Time const &elapsed) const {
        sceneManager.updateCurrentScene(elapsed.asSeconds());
    }

    void Game::handleEvents() {
        nk_input_begin(ctx);
        while (auto event = mainWindow.pollEvent()) {
            if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
                if (key->code == sf::Keyboard::Key::F5) {
                    reloadLuaScripts();
                    continue;
                }
                if (key->code == sf::Keyboard::Key::F12 ||
                    (ui::Console::isOpen() && key->code == sf::Keyboard::Key::Escape)) {
                    console.toggle();
                    continue;
                }
            }
            // while the console is open, keys and clicks only go to it, so typing
            // doesn't steer the ship or pause the game
            const bool forConsoleOnly = ui::Console::isOpen() &&
                (event->is<sf::Event::KeyPressed>() || event->is<sf::Event::KeyReleased>() ||
                 event->is<sf::Event::TextEntered>() || event->is<sf::Event::MouseButtonPressed>() ||
                 event->is<sf::Event::MouseButtonReleased>());
            if (!forConsoleOnly) eventHandler.handleEvent(event);
            if (event.has_value()) nk_sfml_handle_event(&event.value());
        }
        nk_input_end(ctx);

        while (auto const event = sceneManager.getCurrentScene()->getWorld()->getEventDispatcher().poll()) {
            eventHandler.handleEvent(event);
        }
    }

    void Game::run() {
        try {
            runLoop();
        } catch (const std::exception& error) {
            logging::error("Unhandled exception, the game is closing: {}", error.what());
        } catch (...) {
            logging::error("Unhandled non-standard exception, the game is closing");
        }
    }

    void Game::runLoop() {
        sf::Clock clock;
        sf::Time fpsSampleTime = sf::Time::Zero;
        unsigned int fpsSampleFrames = 0;
        unsigned int fps = 0;
        bool hasFpsSample = false;

        nk_colorf bg{};
        bg.r = 0.10f, bg.g = 0.18f, bg.b = 0.24f, bg.a = 1.0f;

        try {
            (void)loadLuaScript("scripts/lua/main.lua");
        } catch (const std::exception& error) {
            logging::error("{}", error.what());
        }


        while (mainWindow.isOpen()) {
            sf::Time elapsed = clock.restart();
            fpsSampleTime += elapsed;
            ++fpsSampleFrames;
            if (fpsSampleTime >= sf::seconds(0.5f)) {
                fps = static_cast<unsigned int>(
                    static_cast<float>(fpsSampleFrames) / fpsSampleTime.asSeconds());
                fpsSampleTime = sf::Time::Zero;
                fpsSampleFrames = 0;
                hasFpsSample = true;
            }

            handleEvents();
            if (closeRequested) break;//very not elegant qwp

            auto isActiveWindow = mainWindow.setActive(true);
            mainWindow.clear(sf::Color(bg.r * 255, bg.g * 255, bg.b * 255, bg.a * 255));

            update(elapsed);

            // the UI is built after the simulation step, so it shows this frame's state; its
            // input was already gathered in handleEvents (L9)
            sceneManager.getCurrentScene()->drawUI(ctx); // fills Nuklear's buffer, drawn below
            console.draw(ctx, mainWindow.getSize(), lua);
            const auto windowSize = mainWindow.getSize();
            const struct nk_rect fpsBounds{
                static_cast<float>(windowSize.x) - 100.0f,
                static_cast<float>(windowSize.y) - 34.0f,
                92.0f,
                26.0f
            };
            nk_style_push_color(ctx, &ctx->style.window.background, nk_rgba(0, 0, 0, 0));
            nk_style_push_style_item(ctx, &ctx->style.window.fixed_background,
                                     nk_style_item_color(nk_rgba(0, 0, 0, 0)));
            if (nk_begin(ctx, "FPS", fpsBounds, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
                nk_layout_row_dynamic(ctx, 22.0f, 1);
                const std::string fpsLabel = hasFpsSample ? "FPS: " + std::to_string(fps) : "FPS: --";
                nk_label(ctx, fpsLabel.c_str(), NK_TEXT_ALIGN_RIGHT | NK_TEXT_ALIGN_MIDDLE);
            }
            nk_end(ctx);
            nk_style_pop_color(ctx);
            nk_style_pop_style_item(ctx);

            // Nuklear draws with its own GL3 shader, VAO and buffers. push/popGLStates
            // can't save those (they only cover the old attribute stack), so instead we
            // let Nuklear draw and then tell SFML to re-apply all of its own GL state.
            nk_sfml_render(NK_ANTI_ALIASING_ON, maxVertexBuffer, maxElementBuffer);//actual render of ui
            mainWindow.resetGLStates();


            mainWindow.display();
        }
        (void)mainWindow.setActive(true);
        nk_sfml_shutdown();
        mainWindow.close();
    }

    void Game::setUpLuaSandbox() {
        // io, os, debug and package (which can load native libraries) stay closed
        lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string,
                           sol::lib::table, sol::lib::utf8);
        // nothing may read files behind the game's back...
        lua["dofile"] = sol::lua_nil;
        lua["loadfile"] = sol::lua_nil;
        // ...or load precompiled bytecode, which can break out of the sandbox
        lua.script(R"(
            local raw_load = load
            load = function(chunk, name, mode, ...)
                if select("#", ...) > 0 then return raw_load(chunk, name, "t", ...) end
                return raw_load(chunk, name, "t")
            end
        )");
        // print goes to game.log, because the windowed build has no console
        lua.set_function("print", [](const sol::variadic_args args, sol::this_state state) {
            const sol::state_view view(state);
            const sol::protected_function toString = view["tostring"];
            std::string line;
            for (const auto& arg : args) {
                if (!line.empty()) line += '\t';
                const sol::protected_function_result text = toString(arg);
                line += text.valid() && text.get_type() == sol::type::string ? text.get<std::string>() : "?";
            }
            logging::info("[lua] {}", line);
        });
        lua.set_function("require", [this](const std::string& name) { return requireModule(name); });

        // math.random and math.randomseed use the game's random source, so a run's seed
        // covers scripts too (L12). Same arguments as Lua's own.
        sol::table math = lua["math"];
        math.set_function("random", [](const sol::variadic_args args, sol::this_state state) -> sol::object {
            auto& random = utility::random();
            if (args.size() == 0) {
                return sol::make_object(state, std::uniform_real_distribution<double>(0.0, 1.0)(random.engine()));
            }
            lua_Integer low = 1;
            lua_Integer high = args[0].as<lua_Integer>();
            if (args.size() >= 2) {
                low = high;
                high = args[1].as<lua_Integer>();
            }
            if (low > high) throw std::runtime_error("bad argument to 'random' (interval is empty)");
            return sol::make_object(state, random.integer<lua_Integer>(low, high));
        });
        math.set_function("randomseed", [](const sol::optional<lua_Integer> seed) {
            auto& random = utility::random();
            random.reseed(seed ? static_cast<std::uint64_t>(*seed) : utility::Random::freshSeed());
        });
    }

    void Game::runScript(scripting::LoadedScript& script) {
        const auto file = utility::modDataPath(script.path);
        if (!std::filesystem::is_regular_file(file)) {
            throw std::runtime_error("Lua script does not exist: " + script.path);
        }
        sol::load_result chunk = lua.load_file(file.string(), sol::load_mode::text);
        if (!chunk.valid()) {
            const sol::error error = chunk;
            throw std::runtime_error("Failed to load Lua script '" + script.path + "': " + error.what());
        }
        sol::environment environment(lua, sol::create, lua.globals());
        sol::protected_function run = chunk;
        environment.set_on(run);

        std::vector<boost::signals2::connection> connections;
        sol::protected_function_result result;
        {
            scripting::ConnectionCapture capture(connections);
            result = run();
        }
        if (!result.valid()) {
            // a half-run script must not leave its event handlers behind
            for (auto& connection : connections) connection.disconnect();
            const sol::error error = result;
            throw std::runtime_error("Failed to run Lua script '" + script.path + "': " + error.what());
        }
        for (auto& connection : script.connections) connection.disconnect();
        script.connections = std::move(connections);
        script.scope = environment;
    }

    std::shared_ptr<scripting::LoadedScript> Game::loadLuaScript(const std::string& path) {
        const auto key = utility::normalizedDataKey(path);
        if (const auto found = scripts.find(key); found != scripts.end()) return found->second;
        if (const auto failed = failedScripts.find(key); failed != failedScripts.end()) {
            throw std::runtime_error(failed->second);
        }

        auto script = std::make_shared<scripting::LoadedScript>();
        script->path = key;
        try {
            runScript(*script);
        } catch (const std::exception& error) {
            failedScripts.emplace(key, error.what());
            throw;
        }
        scripts.emplace(key, script);
        scriptLoadOrder.push_back(script);
        return script;
    }

    scripting::LuaFunctionRef Game::luaFunction(const std::string& scriptPath, const std::string& name) {
        return {scriptPath.empty() ? globalScope : loadLuaScript(scriptPath), name};
    }

    sol::object Game::requireModule(const std::string& name) {
        const bool validName = !name.empty() && name.front() != '.' && name.back() != '.' &&
            name.find("..") == std::string::npos &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.") ==
                std::string::npos;
        if (!validName) {
            throw std::runtime_error("require: bad module name '" + name +
                                     "' (use letters, digits, _ and dots, like \"enemies.common\")");
        }
        if (const auto found = modules.find(name); found != modules.end()) return found->second;
        if (modulesLoading.contains(name)) throw std::runtime_error("require: '" + name + "' requires itself");

        std::string relative = "scripts/lua/" + name;
        std::ranges::replace(relative, '.', '/');
        relative += ".lua";
        const auto file = utility::modDataPath(relative);
        if (!std::filesystem::is_regular_file(file)) {
            throw std::runtime_error("require: no module '" + name + "' (looked for " + relative + ")");
        }
        sol::load_result chunk = lua.load_file(file.string(), sol::load_mode::text);
        if (!chunk.valid()) {
            const sol::error error = chunk;
            throw std::runtime_error("require: " + std::string(error.what()));
        }
        // a module gets its own environment too; what it returns is what require returns
        sol::environment environment(lua, sol::create, lua.globals());
        sol::protected_function run = chunk;
        environment.set_on(run);
        modulesLoading.insert(name);
        sol::protected_function_result result = run();
        modulesLoading.erase(name);
        if (!result.valid()) {
            const sol::error error = result;
            throw std::runtime_error("require '" + name + "': " + error.what());
        }
        sol::object value = result.return_count() > 0 && result.get_type() != sol::type::lua_nil
            ? result.get<sol::object>()
            : sol::make_object(lua, true);
        modules.emplace(name, value);
        return value;
    }

    void Game::reloadLuaScripts() {
        logging::info("Reloading Lua scripts (F5)");
        modules.clear();
        modulesLoading.clear();
        failedScripts.clear();
        // trees are parsed again on the next spawn; running trees keep their nodes
        behaviorTreeIds.clear();
        factory.clearRegisteredBehaviorTrees();
        scripting::resetFailures();
        std::size_t failed = 0;
        for (const auto& script : scriptLoadOrder) {
            try {
                runScript(*script);
            } catch (const std::exception& error) {
                ++failed;
                logging::error("{} (the old version stays active)", error.what());
            }
            // cached functions look again, and hooks that were switched off after an error come back
            ++script->version;
        }
        ++globalScope->version;
        logging::info("Reloaded {} Lua scripts, {} failed", scriptLoadOrder.size() - failed, failed);
    }

    const std::string& Game::getBehaviorTreeId(const std::string& path) {
        const auto key = utility::normalizedDataKey(path);
        if (const auto found = behaviorTreeIds.find(key); found != behaviorTreeIds.end()) return found->second;
        const auto file = utility::modDataPath(key);
        std::ifstream stream(file, std::ios::binary);
        if (!stream) throw std::runtime_error("Failed to open behavior tree " + key);
        std::stringstream contents;
        contents << stream.rdbuf();
        const std::string xml = contents.str();

        // the main tree: main_tree_to_execute if the file names one, else its first tree
        const auto attribute = [&xml](const std::string_view name, std::size_t from) -> std::string {
            const auto at = xml.find(name, from);
            if (at == std::string::npos) return {};
            const auto open = xml.find_first_of("\"'", at + name.size());
            if (open == std::string::npos) return {};
            const auto close = xml.find(xml[open], open + 1);
            return close == std::string::npos ? std::string{} : xml.substr(open + 1, close - open - 1);
        };
        std::string id = attribute("main_tree_to_execute", 0);
        if (id.empty()) {
            if (const auto tree = xml.find("<BehaviorTree"); tree != std::string::npos) id = attribute("ID", tree);
        }
        if (id.empty()) throw std::runtime_error(key + " has no <BehaviorTree ID=...>");

        try {
            factory.registerBehaviorTreeFromText(xml);
        } catch (const std::exception& error) {
            throw std::runtime_error("Failed to load behavior tree " + key + ": " + error.what());
        }
        const auto registered = factory.registeredBehaviorTrees();
        if (std::ranges::find(registered, id) == registered.end()) {
            throw std::runtime_error(key + ": tree '" + id + "' was not registered");
        }
        logging::info("Behavior tree {} loaded (main tree '{}')", key, id);
        return behaviorTreeIds.emplace(key, std::move(id)).first->second;
    }
} // ms
