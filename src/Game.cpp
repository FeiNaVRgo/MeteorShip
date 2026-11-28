//
// Created by iformat on 6/2/26.
//

#include "Game.h"

#include "Components/Projectile.h"
#include "Components/TurretMountLayout.h"
#include "nuklear_config.h"

#define NK_SFML_GL3_IMPLEMENTATION
#include "nuklear_sfml_gl3.h"

#define MAX_VERTEX_BUFFER 512 * 1024
#define MAX_ELEMENT_BUFFER 128 * 1024

#define WINDOW_WIDTH 800
#define WINDOW_HEIGHT 600

#include <glad/glad.h>
#include <behaviortree_cpp/bt_factory.h>
#include <behaviortree_cpp/xml_parsing.h>
#include <sol/sol.hpp>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "BTNodes/IsPlayerVisible.h"
#include "BTNodes/MoveForward.h"
#include "BTNodes/MoveTowards.h"
#include "BTNodes/RandomMovement.h"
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
#include "Utility/Log.h"


namespace ms
{
    Game::Game():
                  save_dir_(utility::config_save_dir("MeteorShip").value_or({})),
                  settings(save_dir_.settings / "settings.json"),
                  worldBox(),
                  sfml_ctx_settings(24, 8, 4, 3, 3),
                  mainWindow(sf::VideoMode({settings->window.width, settings->window.height}), "My window", sf::Style::Default, sf::State::Windowed, sfml_ctx_settings),
                  eventHandler(*this),
                  sceneManager(worldBox.getWorlds()),
                  globalBlackboard(BT::Blackboard::create()) {
        // if no save folder could be made, log next to the working directory instead
        logging::open(save_dir_.logs.empty() ? std::filesystem::path("game.log") : save_dir_.logs / "game.log");
        logging::info("MeteorShip starting");

        // math, string and table are safe for mods; io, os and debug stay closed (see M13)
        lua.open_libraries(sol::lib::base, sol::lib::package, sol::lib::math,
                           sol::lib::string, sol::lib::table);
        scripting::lua_bind(lua, *this);

        {
            //here is where we register all of our nodes for behavior
            bt_nodes::registerLuaBehaviorNodes(factory, *this);
            factory.registerNodeType<bt_nodes::IsPlayerVisible>("IsPlayerVisible");
            factory.registerNodeType<bt_nodes::RotateTowards>("RotateTowards");
            factory.registerNodeType<bt_nodes::MoveForward>("MoveForward");
            factory.registerNodeType<bt_nodes::MoveTowards>("MoveTowards");
            factory.registerNodeType<bt_nodes::RandomMovement>("RandomMovement");
            std::string xml_models = BT::writeTreeNodesModelXML(factory);
            std::ofstream out("models.xml");
            if (out.is_open()) {
                out << xml_models;
                out.close();
            }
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
        audio.loadSounds("./assets/sounds");
        audio.setMasterVolume(static_cast<float>(settings->audio.master_volume));

        //scenes need to be added before registration of components
        sceneManager.addScene<scene_logic::scenes::SceneMain>(*this, "main");
        sceneManager.addScene<scene_logic::scenes::SceneMainMenu>(*this, "main_menu");
        sceneManager.addScene<scene_logic::scenes::SceneSettings>(*this, "settings");

        worldBox.registerComponent<components::Rigidbody>();
        worldBox.registerComponent<components::BoundingBox>();
        worldBox.registerComponent<components::CollisionShape>();
        worldBox.registerComponent<components::Hitbox>();
        worldBox.registerComponent<components::Transform>();
        worldBox.registerComponent<components::Drawable>();
        worldBox.registerComponent<components::Player>();
        worldBox.registerComponent<components::BehaviorTree>();
        worldBox.registerComponent<components::Enemy>();
        worldBox.registerComponent<components::EnemyWeapons>();
        worldBox.registerComponent<components::Pickup>();
        worldBox.registerComponent<components::TurretMountLayout>();
        worldBox.registerComponent<components::Projectile>();
        worldBox.registerComponent<components::DamageAmount>();
        worldBox.registerComponent<components::Health>();
        worldBox.registerComponent<components::Scene>();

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
            loadLuaScript("scripts/lua/main.lua");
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

            sceneManager.getCurrentScene()->drawUI(ctx); // render of ui, puts stuff into nuklear buffer that will be drawn later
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

            auto isActiveWindow = mainWindow.setActive(true);
            mainWindow.clear(sf::Color(bg.r * 255, bg.g * 255, bg.b * 255, bg.a * 255));

            update(elapsed);

            // Nuklear draws with its own GL3 shader, VAO and buffers. push/popGLStates
            // can't save those (they only cover the old attribute stack), so instead we
            // let Nuklear draw and then tell SFML to re-apply all of its own GL state.
            nk_sfml_render(NK_ANTI_ALIASING_ON, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);//actual render of ui
            mainWindow.resetGLStates();


            mainWindow.display();
        }
        (void)mainWindow.setActive(true);
        nk_sfml_shutdown();
        mainWindow.close();
    }

    void Game::loadLuaScript(const std::string& path) {
        const std::filesystem::path scriptPath(path);
        if (!std::filesystem::is_regular_file(scriptPath)) {
            throw std::runtime_error("Lua script does not exist: " + path);
        }
        const auto normalizedPath = std::filesystem::weakly_canonical(scriptPath).string();
        if (loadedLuaScripts.contains(normalizedPath)) return;
        try {
            lua.script_file(normalizedPath);
        } catch (const sol::error& error) {
            throw std::runtime_error("Failed to load Lua script '" + path + "': " + error.what());
        }
        loadedLuaScripts.insert(normalizedPath);
    }
} // ms
