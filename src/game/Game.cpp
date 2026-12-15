#include "game/Game.h"

#include <algorithm>
#include <exception>
#include <filesystem>

#include "engine/Platform/Steam.h"
#include "ui/Console.h"
#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"
#include "game/Lua/lua_bindings.h"
#include "game/Scenes/SceneMain.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Content/Catalog.h"
#include "game/Scenes/SceneScreen.h"
#include "game/Drawing/Actions.h"
#include "game/Screens/Ui.h"

// the game's Steam app id, from CMake (METEORSHIP_STEAM_APP_ID); 0 while developing
#ifndef METEORSHIP_STEAM_APP_ID
#define METEORSHIP_STEAM_APP_ID 0
#endif

namespace ms {
    namespace {
        // behind the starfield, and the window's clear colour in the menus
        constexpr sf::Color backgroundColor{0, 0, 0};
        const sf::ContextSettings contextSettings(24, 8, 4, 3, 3);

        // The save folders, with game.log opened in them, so whatever the members after
        // them log (settings, GPU choice, OpenGL, collision backend) lands in the file.
        // Steam, if the game runs with it; METEORSHIP_STEAM_APP_ID comes from CMake (0 while developing)
        std::unique_ptr<engine::platform::Steam> startSteam() {
            auto steam = std::make_unique<engine::platform::Steam>();
            (void)steam->start({.appId = METEORSHIP_STEAM_APP_ID, .folder = engine::files::executableFolder()});
            return steam;
        }

        engine::saves::SaveDirs openSaveDirsAndLog() {
            auto dirs = engine::saves::config_save_dir("MeteorShip").value_or({});
            // if no save folder could be made, log next to the working directory instead
            engine::log::open(dirs.logs.empty() ? std::filesystem::path("game.log") : dirs.logs / "game.log");
            engine::log::info("MeteorShip starting, data folder {}", engine::files::dataRoot().string());
            return dirs;
        }

        // the window size from the settings, kept between 640x360 and the desktop size
        sf::Vector2u windowSize(const saves::SettingsData::Window& window) {
            const auto desktop = sf::VideoMode::getDesktopMode().size;
            const auto clampSide = [](const int wanted, const unsigned minimum, const unsigned maximum) {
                return std::clamp(static_cast<unsigned>(std::max(wanted, 0)), minimum, std::max(minimum, maximum));
            };
            return {clampSide(window.width, 640u, desktop.x), clampSide(window.height, 360u, desktop.y)};
        }

        // "fullscreen": true in settings.json opens the window fullscreen at the desktop's
        // resolution; width and height are then ignored (L6)
        sf::VideoMode windowMode(const saves::SettingsData::Window& window) {
            return window.fullscreen ? sf::VideoMode::getDesktopMode() : sf::VideoMode(windowSize(window));
        }

        sf::State windowState(const saves::SettingsData::Window& window) {
            return window.fullscreen ? sf::State::Fullscreen : sf::State::Windowed;
        }

        // while the console is open, keys and clicks only go to it, so typing
        // doesn't steer the ship or pause the game
        bool consoleTakes(const sf::Event& event) {
            return ui::Console::isOpen() &&
                   (event.is<sf::Event::KeyPressed>() || event.is<sf::Event::KeyReleased>() ||
                    event.is<sf::Event::TextEntered>() || event.is<sf::Event::MouseButtonPressed>() ||
                    event.is<sf::Event::MouseButtonReleased>());
        }
    }

    Game::Game()
        : saveDirs(openSaveDirsAndLog()),
          settings(saveDirs.settings / "settings.json"),
          steam(startSteam()),
          gpuSetup(engine::graphics::chooseGpu(settings->graphics.gpu)),
          mainWindow(windowMode(settings->window), "MeteorShip", sf::Style::Default, windowState(settings->window),
                     contextSettings),
          openGl(engine::graphics::loadOpenGl(mainWindow)),
          ui(std::make_unique<screens::Ui>(mainWindow)),
          profiles(saveDirs.saves, saveDirs.backups),
          sceneManager(worldBox.getWorlds()),
          behaviorTrees(*this) {
        engine::log::info("GPU: {}", gpuSetup.summary);
        engine::log::info("OpenGL draws on {} ({}, OpenGL {})", openGl.renderer, openGl.vendor, openGl.version);
        collisionDetector.setMinimumPairs(static_cast<std::size_t>(std::max(0, settings->collision.gpu_min_pairs)));
        collisionDetector.useBackend(settings->collision.backend);

        lua::lua_bind(scripts.state(), *this);
        // the views' controllers run in the same state, and find sprites by name in the assets
        ui->setLua(scripts.state());
        ui->setPictures([this](const std::string_view name) { return assetManager.findSprite(name); });
#ifndef NDEBUG
        // node models for Groot (debug builds only), in the cache folder
        if (!saveDirs.cache.empty()) behaviorTrees.writeNodeModels(saveDirs.cache / "models.xml");
#endif

        subscribeToWindowEvents();

        assetManager.loadAssets();
        renderPipeline.init(assetManager);
        loadEffects();
        audio.loadSounds(engine::files::dataPath("assets/sounds"));
        audio.setMasterVolume(static_cast<float>(settings->audio.master_volume));

        // the definitions (which draw turret sprites, so after the assets) and the save files
        catalog = std::make_unique<content::Catalog>(
            content::Catalog::load(content::DefinitionLoader{scripts, assetManager}));
        // the XML + Lua screens' scripts (their layouts are read when first drawn)
        content::DefinitionLoader{scripts, assetManager}.loadScreens();
        profiles.load();
        sceneManager.addScene<scenes::SceneMain>(*this, "main");
        // scenes that are only a view (assets/screens) and its controller (scripts/lua/ui)
        for (const char* screen : {"main_menu", "settings", "graphics_settings", "save_files", "run_slots", "pilot_select", "collection", "record"}) {
            sceneManager.addScene<scenes::SceneScreen>(*this, screen);
        }
        sceneManager.changeScene("main_menu");
    }

    Game::~Game() {
        // Tear the scene and the worlds down first, while the Lua state, assets and the
        // BT factory are all still alive, so nothing depends on member order alone.
        sceneManager.shutdown();
        worldBox.getWorlds().clear();
        engine::log::info("MeteorShip shut down");
    }

    void Game::provideServices(engine::World& world) {
        auto& services = world.getServices();
        services.provide(assetManager);
        services.provide(audio);
        services.provide(scripts);
        // the pointer itself, so every world sees the table F5 loads in its place
        services.provide(actions);
    }

    void Game::subscribeToWindowEvents() {
        windowConnections.emplace_back(events.subscribe<sf::Event::Closed>([this](const auto&) { requestClose(); }));
        windowConnections.emplace_back(events.subscribe<sf::Event::Resized>([this](const sf::Event::Resized& event) {
            // Menus draw with the window's view; give it the new size so they don't stretch.
            // The main scene sets its own camera every frame, and Nuklear reads the size itself.
            mainWindow.setView(engine::core::pixelView(sf::Vector2f(event.size)));
            // remembered in settings.json, which is written when the game closes
            settings->window.width = static_cast<int>(event.size.x);
            settings->window.height = static_cast<int>(event.size.y);
        }));
    }

    void Game::loadEffects() {
        actions = content::loadActionTable(engine::files::dataPath("assets/effects/actions.json"), {.manager = &scripts});
        look = content::loadLook(engine::files::dataPath("assets/effects/look.json"));
        applyGraphicsSettings();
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
        loadEffects();
        startPostEffects();
        engine::log::info("Reloaded actions.json and look.json");
    }

    void Game::startPostEffects() {
        for (const int id : postEffectIds) renderPipeline.removeScreenEffect(id);
        postEffectIds.clear();
        for (const auto& spec : look.post) {
            // permanent: the look's chain runs as long as the world is drawn
            auto effect = drawing::makeShaderEffect(assetManager, spec.name, 0.f, spec.uniforms);
            if (const int id = renderPipeline.addScreenEffect(std::move(effect))) postEffectIds.push_back(id);
        }
    }

    void Game::reloadScripts() {
        engine::log::info("Reloading Lua scripts (F5)");
        behaviorTrees.forgetTrees();
        // listeners the scripts registered come back when the scripts run again
        (void)scripts.state().safe_script("if effects then effects._listeners = {}; effects._frame = {} end");
        scripts.reloadAll();
        assetManager.reloadShaders();
        reloadEffects();
        ui->reloadScreens();
    }

    bool Game::handleGlobalKey(const sf::Event& event) {
        const auto* key = event.getIf<sf::Event::KeyPressed>();
        if (!key) return false;
        if (key->code == sf::Keyboard::Key::F5) {
            reloadScripts();
            return true;
        }
        if (key->code == sf::Keyboard::Key::F12 ||
            (ui::Console::isOpen() && key->code == sf::Keyboard::Key::Escape)) {
            ui->toggleConsole();
            return true;
        }
        return false;
    }

    void Game::handleEvents() {
        ui->beginInput();
        while (auto event = mainWindow.pollEvent()) {
            if (handleGlobalKey(*event)) continue;
            // while a text field is typed into, the keys are the UI's only
            const bool typing = ui->takesKeyboard() && (event->is<sf::Event::KeyPressed>() || event->is<sf::Event::KeyReleased>() ||
                                                         event->is<sf::Event::TextEntered>());
            if (!consoleTakes(*event) && !typing) events.publish(*event);
            ui->handle(*event);
        }
        ui->endInput();

        if (const auto world = getCurrentWorld()) world->getEventDispatcher().drainInto(events);
    }

    void Game::frame(const sf::Time elapsed) {
        steam->update(elapsed.asSeconds());
        ui->beginFrame(elapsed.asSeconds());
        (void)mainWindow.setActive(true);
        mainWindow.clear(backgroundColor);

        sceneManager.updateCurrentScene(elapsed.asSeconds());

        // the UI is built after the simulation step, so it shows this frame's state; its
        // input was already gathered in handleEvents (L9)
        if (auto* scene = sceneManager.getCurrentScene()) scene->drawUI(*ui);
        ui->endFrame(scripts.state());

        mainWindow.display();
    }

    void Game::run() {
        try {
            try {
                (void)scripts.load("scripts/lua/main.lua");
            } catch (const std::exception& error) {
                // a broken main.lua is logged; the game runs without it
                engine::log::error("{}", error.what());
            }

            sf::Clock clock;
            while (mainWindow.isOpen()) {
                const sf::Time elapsed = clock.restart();
                handleEvents();
                if (closeRequested) break;
                frame(elapsed);
            }
        } catch (const std::exception& error) {
            engine::log::error("Unhandled exception, the game is closing: {}", error.what());
        } catch (...) {
            engine::log::error("Unhandled non-standard exception, the game is closing");
        }
        // Gone from the screen at once. The window itself, and the OpenGL context the
        // UI and the render pipeline free their resources in, close with the Game.
        mainWindow.setVisible(false);
    }
} // ms
