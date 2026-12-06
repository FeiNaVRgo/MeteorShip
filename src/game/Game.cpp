#include "game/Game.h"

#include "engine/nuklear_config.h"

#define NK_SFML_GL3_IMPLEMENTATION
#include "engine/nuklear_sfml_gl3.h"

#include <glad/glad.h>

#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "game/LuaBindings/lua_bindings.h"
#include "game/SceneLogic/Scenes/SceneGraphicsSettings.h"
#include "game/SceneLogic/Scenes/SceneMain.h"
#include "game/SceneLogic/Scenes/SceneMainMenu.h"
#include "game/SceneLogic/Scenes/SceneSettings.h"
#include "game/Systems/Drawing/Actions.h"
#include "engine/Graphics/GpuChoice.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Math.h"

namespace ms {
    namespace {
        // Nuklear's vertex and index buffers for one frame of UI
        constexpr int maxVertexBuffer = 512 * 1024;
        constexpr int maxElementBuffer = 128 * 1024;
        const sf::ContextSettings contextSettings(24, 8, 4, 3, 3);

        // the window size from the settings, kept between 640x360 and the desktop size
        sf::Vector2u windowSize(const engine::utility::SettingsData::Window& window) {
            const auto desktop = sf::VideoMode::getDesktopMode().size;
            const auto clampSide = [](const int wanted, const unsigned minimum, const unsigned maximum) {
                return std::clamp(static_cast<unsigned>(std::max(wanted, 0)), minimum, std::max(minimum, maximum));
            };
            return {clampSide(window.width, 640u, desktop.x), clampSide(window.height, 360u, desktop.y)};
        }

        // "fullscreen": true in settings.json opens the window fullscreen at the desktop's
        // resolution; width and height are then ignored (L6)
        sf::VideoMode windowMode(const engine::utility::SettingsData::Window& window) {
            return window.fullscreen ? sf::VideoMode::getDesktopMode() : sf::VideoMode(windowSize(window));
        }

        sf::State windowState(const engine::utility::SettingsData::Window& window) {
            return window.fullscreen ? sf::State::Fullscreen : sf::State::Windowed;
        }

        // while the console is open, keys and clicks only go to it, so typing
        // doesn't steer the ship or pause the game
        bool consoleTakes(const sf::Event& event) {
            return engine::ui::Console::isOpen() &&
                   (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() ||
                    event.is<sf::Event::TextEntered>() || event.is<sf::Event::MouseButtonPressed>() ||
                    event.is<sf::Event::MouseButtonReleased>());
        }
    }

    Game::Game()
        : saveDirs(engine::utility::config_save_dir("MeteorShip").value_or({})),
          settings(saveDirs.settings / "settings.json"),
          // before the window: OpenGL settles on a GPU when its first context is made
          gpuChoice(engine::graphics::preferGpu(settings->graphics.gpu != "system")),
          mainWindow(windowMode(settings->window), "MeteorShip", sf::Style::Default, windowState(settings->window),
                     contextSettings),
          sceneManager(worldBox.getWorlds()),
          behaviorTrees(*this) {
        // if no save folder could be made, log next to the working directory instead
        engine::logging::open(saveDirs.logs.empty() ? std::filesystem::path("game.log") : saveDirs.logs / "game.log");
        engine::logging::info("MeteorShip starting, data folder {}", engine::utility::dataRoot().string());
        engine::logging::info("GPU: {}", gpuChoice);
        collisionDetector.setMinimumPairs(static_cast<std::size_t>(std::max(0, settings->collision.gpu_min_pairs)));
        collisionDetector.useBackend(settings->collision.backend);

        scripting::lua_bind(scripts.state(), *this);
        behaviorTrees.getGlobalBlackboard()->set("game_ptr", this);
#ifndef NDEBUG
        // node models for Groot (debug builds only), in the cache folder
        if (!saveDirs.cache.empty()) behaviorTrees.writeNodeModels(saveDirs.cache / "models.xml");
#endif

        initGraphics();
        subscribeToWindowEvents();

        assetManager.loadAssets();
        renderPipeline.init(assetManager);
        actions = content::loadActionTable(engine::utility::dataPath("assets/effects/actions.json"), {.manager = &scripts});
        look = content::loadLook(engine::utility::dataPath("assets/effects/look.json"));
        applyGraphicsSettings();
        audio.loadSounds(engine::utility::dataPath("assets/sounds"));
        audio.setMasterVolume(static_cast<float>(settings->audio.master_volume));

        sceneManager.addScene<scene_logic::scenes::SceneMain>(*this, "main");
        sceneManager.addScene<scene_logic::scenes::SceneMainMenu>(*this, "main_menu");
        sceneManager.addScene<scene_logic::scenes::SceneSettings>(*this, "settings");
        sceneManager.addScene<scene_logic::scenes::SceneGraphicsSettings>(*this, "graphics_settings");
        sceneManager.changeScene("main_menu");
    }

    Game::~Game() {
        // Tear the scene and the worlds down first, while the Lua state, assets and the
        // BT factory are all still alive, so nothing depends on member order alone.
        sceneManager.shutdown();
        worldBox.getWorlds().clear();
        engine::logging::info("MeteorShip shut down");
    }

    void Game::initGraphics() {
        (void)mainWindow.setActive(true);
        // necessary for the Nuklear UI to work
        if (!gladLoadGL()) throw std::runtime_error("Failed to load OpenGL functions (gladLoadGL)");
        const auto text = [](const GLenum name) {
            const auto* value = reinterpret_cast<const char*>(glGetString(name));
            return std::string(value ? value : "unknown");
        };
        renderer = text(GL_RENDERER);
        engine::logging::info("OpenGL draws on {} ({}, OpenGL {})", renderer, text(GL_VENDOR), text(GL_VERSION));
        glViewport(0, 0, static_cast<GLsizei>(mainWindow.getSize().x), static_cast<GLsizei>(mainWindow.getSize().y));
        ctx = nk_sfml_init(&mainWindow);
        nk_sfml_font_stash_begin(&atlas);
        nk_sfml_font_stash_end();
    }

    void Game::subscribeToWindowEvents() {
        windowConnections.emplace_back(events.subscribe<sf::Event::Closed>([this](const auto&) { requestClose(); }));
        windowConnections.emplace_back(events.subscribe<sf::Event::Resized>([this](const sf::Event::Resized& event) {
            // Menus draw with the window's view; give it the new size so they don't stretch.
            // The main scene sets its own camera every frame, and Nuklear reads the size itself.
            mainWindow.setView(engine::utility::pixelView(sf::Vector2f(event.size)));
            // remembered in settings.json, which is written when the game closes
            settings->window.width = static_cast<int>(event.size.x);
            settings->window.height = static_cast<int>(event.size.y);
        }));
    }

    void Game::applyGraphicsSettings() {
        // the look first, then what the player chose on top
        auto merged = look.settings;
        const auto& video = settings->graphics;
        merged.bloom = video.bloom;
        merged.bloomIntensity = static_cast<float>(std::clamp(video.bloom_intensity, 0.0, 3.0));
        merged.vignette = static_cast<float>(std::clamp(video.vignette, 0.0, 1.0));
        merged.lighting = video.lighting;
        merged.ambient = static_cast<float>(std::clamp(video.ambient, 0.0, 4.0));
        merged.normalMaps = video.normal_maps;
        merged.normalStrength = static_cast<float>(std::clamp(video.normal_strength, 0.0, 2.0));
        merged.screenEffects = video.screen_effects;
        renderPipeline.settings = merged;
    }

    void Game::reloadEffects() {
        actions = content::loadActionTable(engine::utility::dataPath("assets/effects/actions.json"), {.manager = &scripts});
        look = content::loadLook(engine::utility::dataPath("assets/effects/look.json"));
        applyGraphicsSettings();
        startPostEffects();
        engine::logging::info("Reloaded actions.json and look.json");
    }

    void Game::startPostEffects() {
        for (const int id : postEffectIds) renderPipeline.removeScreenEffect(id);
        postEffectIds.clear();
        for (const auto& spec : look.post) {
            // permanent: the look's chain runs as long as the world is drawn
            auto effect = systems::makeShaderEffect(assetManager, spec.name, 0.f, spec.uniforms);
            if (const int id = renderPipeline.addScreenEffect(std::move(effect))) postEffectIds.push_back(id);
        }
    }

    void Game::update(const sf::Time& elapsed) const {
        sceneManager.updateCurrentScene(elapsed.asSeconds());
    }

    void Game::handleEvents() {
        nk_input_begin(ctx);
        while (auto event = mainWindow.pollEvent()) {
            if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
                if (key->code == sf::Keyboard::Key::F5) {
                    reloadScripts();
                    continue;
                }
                if (key->code == sf::Keyboard::Key::F12 ||
                    (engine::ui::Console::isOpen() && key->code == sf::Keyboard::Key::Escape)) {
                    console.toggle();
                    continue;
                }
            }
            if (!consoleTakes(*event)) events.publish(*event);
            nk_sfml_handle_event(&*event);
        }
        nk_input_end(ctx);

        if (const auto world = getCurrentWorld()) world->getEventDispatcher().drainInto(events);
    }

    void Game::reloadScripts() {
        engine::logging::info("Reloading Lua scripts (F5)");
        behaviorTrees.forgetTrees();
        // listeners the scripts registered come back when the scripts run again
        (void)scripts.state().safe_script("if effects then effects._listeners = {}; effects._frame = {} end");
        scripts.reloadAll();
        assetManager.reloadShaders();
        reloadEffects();
    }

    void Game::run() {
        try {
            runLoop();
        } catch (const std::exception& error) {
            engine::logging::error("Unhandled exception, the game is closing: {}", error.what());
        } catch (...) {
            engine::logging::error("Unhandled non-standard exception, the game is closing");
        }
    }

    void Game::frame(const sf::Time elapsed) {
        fps.addFrame(elapsed);
        (void)mainWindow.setActive(true);
        mainWindow.clear(BackgroundColor);

        update(elapsed);

        // the UI is built after the simulation step, so it shows this frame's state; its
        // input was already gathered in handleEvents (L9)
        const auto window = mainWindow.getSize();
        if (auto* scene = sceneManager.getCurrentScene()) scene->drawUI(ctx);
        console.draw(ctx, window, scripts.state());
        fps.draw(ctx, window);

        // Nuklear draws with its own GL3 shader, VAO and buffers. push/popGLStates
        // can't save those (they only cover the old attribute stack), so instead we
        // let Nuklear draw and then tell SFML to re-apply all of its own GL state.
        nk_sfml_render(NK_ANTI_ALIASING_ON, maxVertexBuffer, maxElementBuffer);
        mainWindow.resetGLStates();
        mainWindow.display();
    }

    void Game::runLoop() {
        try {
            (void)scripts.load("scripts/lua/main.lua");
        } catch (const std::exception& error) {
            engine::logging::error("{}", error.what());
        }

        sf::Clock clock;
        while (mainWindow.isOpen()) {
            const sf::Time elapsed = clock.restart();
            handleEvents();
            if (closeRequested) break;
            frame(elapsed);
        }
        (void)mainWindow.setActive(true);
        nk_sfml_shutdown();
        mainWindow.close();
    }
} // ms
