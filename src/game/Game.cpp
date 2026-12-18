#include "game/Game.h"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <filesystem>

#include "ui/Console.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/FileIO.h"
#include "engine/Scripting/LuaApiDump.h"
#include "engine/Core/Log.h"
#include "game/Lua/lua_bindings.h"
#include "game/Saves/Migrations.h"
#include "game/Scenes/SceneMain.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Content/Catalog.h"
#include "game/Scenes/SceneScreen.h"
#include "game/Drawing/Actions.h"
#include "game/Enemies/Behavior/Nodes.h"
#include "game/Screens/Ui.h"
#include "game/Ship/Controls.h"

// the game's Steam app id, from CMake (METEORSHIP_STEAM_APP_ID); 0 while developing
#ifndef METEORSHIP_STEAM_APP_ID
#define METEORSHIP_STEAM_APP_ID 0
#endif

namespace ms {
    engine::app::AppInfo<saves::SettingsData> appInfo() {
        return {
            .name = "MeteorShip",
            .title = "MeteorShip",
            .steam = {.appId = METEORSHIP_STEAM_APP_ID, .offVariable = "METEORSHIP_NO_STEAM"},
            // behind the starfield, and the window's clear colour in the menus
            .clearColor = sf::Color::Black,
            .window = [](saves::SettingsData& settings) -> engine::app::WindowSettings& { return settings.window; },
            .gpu = [](const saves::SettingsData& settings) { return settings.graphics.gpu; },
            .settingsFormat = saves::settingsFormat(),
#ifdef METEORSHIP_DATA_DIR
            // a development build reads the engine's shaders and kernel from the source folder
            // too, like the game's data, so F5 picks up edits to them
            .engineSource = std::filesystem::path(METEORSHIP_DATA_DIR) / "src" / "engine",
#endif
        };
    }

    Game::Game()
        : GameApp(appInfo()),
          ui(std::make_unique<screens::Ui>(getMainWindow())),
          profiles(getSaveDirs().saves, getSaveDirs().backups),
          controls(ship::controlActions(), getSettings()->controls),
          luaLayers(getInput()) {
        // the console above everything, then the views; scenes add their own under them
        getInput().add(ui->consoleLayer(), engine::input::LayerPlace::Tools);
        getInput().add(*ui, engine::input::LayerPlace::Ui);
        focusLost = getEvents().subscribe<sf::Event::FocusLost>([this](const auto&) { applyAudioSettings(); });
        focusGained = getEvents().subscribe<sf::Event::FocusGained>([this](const auto&) { applyAudioSettings(); });

        auto& settings = getSettings();
        auto& collisionDetector = getCollisionDetector();
        collisionDetector.setMinimumPairs(static_cast<std::size_t>(std::max(0, settings->collision.gpu_min_pairs)));
        collisionDetector.useBackend(settings->collision.backend);

        auto& scripts = getScripts();
        auto& assets = getAssetManager();
        enemies::behavior::registerNodes(behaviorTrees, *this);
        lua::lua_bind(scripts.state(), *this);
        // what the bindings give Lua, to diff when they change (engine/Scripting/LuaApiDump.h)
        if (const char* dump = std::getenv("METEORSHIP_LUA_API_DUMP")) {
            if (const auto error = engine::files::writeTextFileAtomic(dump, engine::scripting::describeLuaApi(scripts.state()))) {
                engine::log::warn("Lua API dump: {}", *error);
            }
        }
        // the views' controllers run in the same state, and find sprites by name in the assets
        ui->showFps(settings->display.show_fps);
        ui->setLua(scripts.state());
        ui->setPictures([&assets](const std::string_view name) { return assets.findSprite(name); });
#ifndef NDEBUG
        // node models for Groot (debug builds only), in the cache folder
        if (!getSaveDirs().cache.empty()) behaviorTrees.writeNodeModels(getSaveDirs().cache / "models.xml");
#endif

        assets.loadAssets();
        getRenderPipeline().init(assets);
        loadEffects();
        getAudio().loadSounds(engine::files::dataPath("assets/sounds"));
        applyAudioSettings();

        // the definitions (which draw turret sprites, so after the assets) and the save files
        catalog = std::make_unique<content::Catalog>(
            content::Catalog::load(content::DefinitionLoader{scripts, assets}));
        // the XML + Lua screens' scripts (their layouts are read when first drawn)
        content::DefinitionLoader{scripts, assets}.loadScreens();
        profiles.load();
        auto& sceneManager = getSceneManager();
        sceneManager.addScene<scenes::SceneMain>(*this, "main");
        // scenes that are only a view (assets/screens) and its controller (scripts/lua/ui)
        for (const char* screen : {"main_menu", "settings", "save_files", "run_slots", "pilot_select", "collection", "record"}) {
            sceneManager.addScene<scenes::SceneScreen>(*this, screen);
        }
        sceneManager.changeScene("main_menu");
    }

    Game::~Game() {
        // The scenes and their worlds first, while the catalog, the UI, the BT factory and
        // the App's Lua state and assets are all still alive.
        clearScenes();
        getInput().remove(ui->consoleLayer());
        getInput().remove(*ui);
    }

    void Game::provideServices(engine::World& world) {
        // the pointer itself, so every world sees the table F5 loads in its place
        world.getServices().provide(actions);
        world.getServices().provide(controls);
        world.getServices().provide(getSettings()->gameplay);
        // every event raised in it plays its effect list (actions.json)
        drawing::playEffectsOnEvents(world);
    }

    void Game::windowRecreated() { ui->windowRecreated(); }

    void Game::loadEffects() {
        actions = content::loadActionTable(engine::files::dataPath("assets/effects/actions.json"),
                                           {.manager = &getScripts()});
        look = content::loadLook(engine::files::dataPath("assets/effects/look.json"));
        applyGraphicsSettings();
    }

    void Game::applyGraphicsSettings() {
        // the look first, then what the player chose on top
        auto merged = look.settings;
        const auto& video = getSettings()->graphics;
        merged.bloom = video.bloom;
        merged.bloomIntensity = static_cast<float>(std::clamp(video.bloom_intensity, 0.0, 3.0));
        merged.vignette = static_cast<float>(std::clamp(video.vignette, 0.0, 1.0));
        merged.lighting = video.lighting;
        merged.ambient = static_cast<float>(std::clamp(video.ambient, 0.0, 4.0));
        merged.normalMaps = video.normal_maps;
        merged.normalStrength = static_cast<float>(std::clamp(video.normal_strength, 0.0, 2.0));
        merged.screenEffects = video.screen_effects;
        merged.brightness = look.settings.brightness + static_cast<float>(std::clamp(video.brightness, -0.5, 0.5));
        merged.saturation = look.settings.saturation * static_cast<float>(std::clamp(video.saturation, 0.0, 2.0));
        getRenderPipeline().settings = merged;
    }

    void Game::applyAudioSettings() {
        const auto& audio = getSettings()->audio;
        const bool silent = audio.mute_unfocused && !getInput().hasFocus();
        getAudio().setMasterVolume(silent ? 0.f : static_cast<float>(std::clamp(audio.master_volume, 0.0, 1.0)));
    }

    void Game::applyDisplaySettings() { ui->showFps(getSettings()->display.show_fps); }

    void Game::reloadEffects() {
        loadEffects();
        startPostEffects();
        engine::log::info("Reloaded actions.json and look.json");
    }

    void Game::startPostEffects() {
        auto& pipeline = getRenderPipeline();
        for (const int id : postEffectIds) pipeline.removeScreenEffect(id);
        postEffectIds.clear();
        for (const auto& spec : look.post) {
            // permanent: the look's chain runs as long as the world is drawn
            auto effect = drawing::makeShaderEffect(getAssetManager(), spec.name, 0.f, spec.uniforms);
            if (const int id = pipeline.addScreenEffect(std::move(effect))) postEffectIds.push_back(id);
        }
    }

    void Game::start() {
        try {
            (void)getScripts().load("scripts/lua/main.lua");
        } catch (const std::exception& error) {
            // a broken main.lua is logged; the game runs without it
            engine::log::error("{}", error.what());
        }
    }

    void Game::beforeReload() {
        behaviorTrees.forgetTrees();
        // the scripts add their layers again as they run
        luaLayers.clear();
        // listeners the scripts registered come back when the scripts run again
        (void)getScripts().state().safe_script("if effects then effects._frame = {} end");
    }

    void Game::afterReload() {
        reloadEffects();
        ui->reloadScreens();
    }

    void Game::beginInput() { ui->beginInput(); }

    void Game::endInput() { ui->endInput(); }

    void Game::beginFrame(const float seconds) { ui->beginFrame(seconds); }

    void Game::endFrame() { ui->endFrame(getScripts().state()); }
} // ms
