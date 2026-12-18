#ifndef METEORSHIP_APP_H
#define METEORSHIP_APP_H

// The shell a game built on the engine runs in. App<Settings> makes, in this order:
//   - the save folders (saves::config_save_dir) with the log opened in them, so whatever
//     comes after logs into the file;
//   - the player's settings, a Settings struct of the game's, kept in settings.json as a
//     versioned file (engine/Saves/SaveFile.h; AppInfo::settingsFormat) and saved on exit;
//   - Steam (it hooks the overlay into OpenGL, so before the window);
//   - the GPU choice (OpenGL settles on a GPU when its first context is made);
//   - the Lua state, declared above everything that keeps Lua objects so those go first;
//   - the window and OpenGL, the event bus, the assets, the render pipeline, the audio,
//     the collision detector, and the scenes with their worlds;
// and runs the main loop: window events (F5 reloads, the rest go to the game's hooks, the
// event bus and its UI), the current world's queued events onto the bus, then a frame (the
// current scene's update and UI) until the window closes or requestClose().
//
// A game derives from it, passing an AppInfo (its name, Steam id, where its settings keep
// the window and the GPU choice), and fills in the hooks below: what it loads at start,
// what F5 reloads besides scripts and shaders, how window events reach its UI, and its UI
// each frame. MeteorShip: class Game : public App<saves::SettingsData>.

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/System/Clock.hpp>
#include <SFML/Window/ContextSettings.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/VideoMode.hpp>

#include "engine/App/WindowSettings.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Assets/EngineFiles.h"
#include "engine/Audio/AudioManager.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"
#include "engine/ECS/World.h"
#include "engine/Events/EventBus.h"
#include "engine/Files/DataPath.h"
#include "engine/Graphics/GpuChoice.h"
#include "engine/Graphics/OpenGl.h"
#include "engine/Graphics/RenderPipeline.h"
#include "engine/Physics/OpenCLCollisionDetector.h"
#include "engine/Platform/Steam.h"
#include "engine/Saves/SavePath.h"
#include "engine/Saves/SaveFile.h"
#include "engine/Scenes/SceneManager.h"
#include "engine/Scripting/ScriptManager.h"

namespace ms::engine::app {
    // What a game tells App about itself.
    template<typename Settings>
    struct AppInfo {
        std::string name;  // the save folder's name and the log's ("MeteorShip")
        std::string title; // the window's; the name when empty
        // Steam's app id and its off switch; folder empty: next to the executable
        platform::Steam::Options steam;
        sf::ContextSettings context{24, 8, 4, 3, 3};
        sf::Color clearColor = sf::Color::Black;  // the window behind everything
        sf::Vector2u minimumWindow{640, 360};     // the smallest window it opens
        std::optional<sf::Keyboard::Key> reloadKey = sf::Keyboard::Key::F5; // reloads (reload())
        assets::AssetManager::Folders assetFolders; // where its assets are
        std::string scripts = "scripts/lua";      // where Lua's require() looks
        // where its settings keep the window and which GPU draws ("fastest", "system" or a
        // PCI address, engine/Graphics/GpuChoice.h); without them, a default window on the
        // fastest GPU
        std::function<WindowSettings&(Settings&)> window;
        std::function<std::string(const Settings&)> gpu;
        // settings.json's version and the migrations that bring an older one up to it
        // (engine/Saves/SaveFile.h)
        saves::Format settingsFormat{.what = "settings"};
        // the engine's source folder (src/engine), read before the engine's built-in
        // shaders and kernel so F5 picks up edits to them; empty in a build you hand out
        // (engine/Assets/EngineFiles.h)
        std::filesystem::path engineSource;
    };

    template<typename Settings>
    class App {
        using AssetManager = assets::AssetManager;

        AppInfo<Settings> info;
        saves::SaveDirs saveDirs;
        saves::File<Settings> settings;
        WindowSettings defaultWindow; // when the game's settings keep none
        std::unique_ptr<platform::Steam> steam;
        graphics::GpuSetup gpuSetup;
        // The Lua state stays declared above everything that stores Lua objects (worlds and
        // their projectiles, event handlers, assets, a game's BT nodes), so those go first.
        scripting::ScriptManager scripts;
        WorldBox worldBox;
        sf::RenderWindow mainWindow;
        graphics::OpenGlInfo openGl;
        EventBus events;
        AssetManager assetManager;
        // owns render textures, so it must go before the window closes (declared after it)
        graphics::RenderPipeline renderPipeline;
        audio::AudioManager audio;
        physics::OpenCLCollisionDetector collisionDetector;
        // after the worlds' other owners above, and gone before the Lua state
        scenes::SceneManager sceneManager;
        std::vector<boost::signals2::scoped_connection> windowConnections;
        bool closeRequested = false;

        static saves::SaveDirs openSaveDirsAndLog(const AppInfo<Settings>& info) {
            auto dirs = saves::config_save_dir(info.name).value_or(saves::SaveDirs{});
            // if no save folder could be made, log next to the working directory instead
            log::open(dirs.logs.empty() ? std::filesystem::path("game.log") : dirs.logs / "game.log");
            log::info("{} starting, data folder {}", info.name, files::dataRoot().string());
            return dirs;
        }

        static std::unique_ptr<platform::Steam> startSteam(platform::Steam::Options options) {
            if (options.folder.empty()) options.folder = files::executableFolder();
            auto started = std::make_unique<platform::Steam>();
            (void)started->start(options);
            return started;
        }

        // the window size from the settings, kept between the minimum and the desktop size
        sf::Vector2u windowSize() {
            const auto& window = windowSettings();
            const auto desktop = sf::VideoMode::getDesktopMode().size;
            const auto clampSide = [](const int wanted, const unsigned minimum, const unsigned maximum) {
                return std::clamp(static_cast<unsigned>(std::max(wanted, 0)), minimum, std::max(minimum, maximum));
            };
            return {clampSide(window.width, info.minimumWindow.x, desktop.x),
                    clampSide(window.height, info.minimumWindow.y, desktop.y)};
        }

        // fullscreen opens the window at the desktop's resolution; width and height are then ignored
        sf::VideoMode windowMode() {
            return windowSettings().fullscreen ? sf::VideoMode::getDesktopMode() : sf::VideoMode(windowSize());
        }

        // borderless fullscreen is a plain window over the whole desktop
        sf::State windowState() {
            const auto& window = windowSettings();
            return window.fullscreen && !window.borderless ? sf::State::Fullscreen : sf::State::Windowed;
        }

        std::uint32_t windowStyle() {
            const auto& window = windowSettings();
            return window.fullscreen && window.borderless ? sf::Style::None : sf::Style::Default;
        }

        // the window's shape as it was made, to tell what applyWindow() must make anew
        struct MadeAs {
            bool fullscreen = false;
            bool borderless = false;
        } madeAs;

        void makeWindow() {
            mainWindow.create(windowMode(), info.title.empty() ? info.name : info.title, windowStyle(), windowState(),
                              info.context);
            madeAs = {windowSettings().fullscreen, windowSettings().borderless};
            if (madeAs.fullscreen && madeAs.borderless) mainWindow.setPosition({0, 0});
            mainWindow.setView(core::pixelView(sf::Vector2f(mainWindow.getSize())));
        }

        // vsync, else the frame limit (SFML says never both)
        void applyFrameRate() {
            const auto& window = windowSettings();
            mainWindow.setVerticalSyncEnabled(window.vsync);
            mainWindow.setFramerateLimit(window.vsync ? 0u : static_cast<unsigned>(std::clamp(window.frame_limit, 0, 1000)));
        }

        // a windowed window in the middle of the desktop
        void centerWindow() {
            const auto desktop = sf::Vector2i(sf::VideoMode::getDesktopMode().size);
            const auto size = sf::Vector2i(mainWindow.getSize());
            mainWindow.setPosition({std::max(0, (desktop.x - size.x) / 2), std::max(0, (desktop.y - size.y) / 2)});
        }

        void subscribeToWindowEvents() {
            windowConnections.emplace_back(events.subscribe<sf::Event::Closed>([this](const auto&) { requestClose(); }));
            windowConnections.emplace_back(events.subscribe<sf::Event::Resized>([this](const sf::Event::Resized& event) {
                // screens drawn with the window's view don't stretch
                mainWindow.setView(core::pixelView(sf::Vector2f(event.size)));
                // a windowed size is remembered in the settings (fullscreen is the desktop's)
                if (madeAs.fullscreen) return;
                windowSettings().width = static_cast<int>(event.size.x);
                windowSettings().height = static_cast<int>(event.size.y);
            }));
        }

        // the window's events to the game's hooks, the bus and its UI, then the current
        // world's queued events to the bus
        void handleEvents() {
            beginInput();
            while (auto event = mainWindow.pollEvent()) {
                if (const auto* key = event->getIf<sf::Event::KeyPressed>(); key && info.reloadKey && key->code == *info.reloadKey) {
                    reload();
                    continue;
                }
                const auto route = routeEvent(*event);
                if (route == EventRoute::Taken) continue;
                if (route == EventRoute::Everyone) events.publish(*event);
                uiEvent(*event);
            }
            endInput();
            if (const auto world = getCurrentWorld()) world->getEventDispatcher().drainInto(events);
        }

        // one frame: Steam, the scene's update and UI, then the picture on screen
        void frame(const sf::Time elapsed) {
            steam->update(elapsed.asSeconds());
            beginFrame(elapsed.asSeconds());
            (void)mainWindow.setActive(true);
            mainWindow.clear(info.clearColor);
            sceneManager.updateCurrentScene(elapsed.asSeconds());
            // the UI is built after the simulation step, so it shows this frame's state; its
            // input was already gathered in handleEvents
            if (auto* scene = sceneManager.getCurrentScene()) scene->drawUI();
            endFrame();
            mainWindow.display();
        }

    protected:
        // where a window event goes after the game's hooks have looked at it
        enum class EventRoute {
            Everyone, // the event bus, then the game's UI (uiEvent)
            UiOnly,   // only the game's UI (typing into a text field, an open console)
            Taken,    // nowhere else: the game handled it (a global key)
        };

        // ---- the game's hooks ----

        // run() first calls start(): what needs the whole game made (a main script)
        virtual void start() {}
        // F5 (AppInfo::reloadKey): before the scripts run again, and after scripts and shaders
        virtual void beforeReload() {}
        virtual void afterReload() {}
        // each frame, around the window's events
        virtual void beginInput() {}
        virtual EventRoute routeEvent(const sf::Event&) { return EventRoute::Everyone; }
        virtual void uiEvent(const sf::Event&) {}
        virtual void endInput() {}
        // each frame, around the scene's update and UI
        virtual void beginFrame(float) {}
        virtual void endFrame() {}
        // what a new world's systems and scripts find by type besides the engine's
        // (makeWorld): the game's own tables and services
        virtual void provideServices(World&) {}
        // applyWindow() made the window anew (fullscreen on or off): OpenGL objects that
        // contexts don't share (vertex arrays) must be made again
        virtual void windowRecreated() {}

    public:
        explicit App(AppInfo<Settings> appInfo)
            : info(std::move(appInfo)),
              saveDirs(openSaveDirsAndLog(info)),
              settings(saveDirs.settings / "settings.json", info.settingsFormat, saveDirs.backups),
              steam(startSteam(info.steam)),
              gpuSetup(graphics::chooseGpu(info.gpu ? info.gpu(settings.get()) : std::string("fastest"))),
              mainWindow(windowMode(), info.title.empty() ? info.name : info.title, windowStyle(), windowState(),
                         info.context),
              openGl(graphics::loadOpenGl(mainWindow)),
              assetManager(info.assetFolders),
              sceneManager(worldBox.getWorlds()) {
            // before anything loads the engine's shaders or its kernel (the game's constructor)
            assets::setEngineSourceFolder(info.engineSource);
            if (!info.engineSource.empty()) log::info("Engine shaders and kernel read from {}", info.engineSource.string());
            log::info("GPU: {}", gpuSetup.summary);
            log::info("OpenGL draws on {} ({}, OpenGL {})", openGl.renderer, openGl.vendor, openGl.version);
            madeAs = {windowSettings().fullscreen, windowSettings().borderless};
            if (madeAs.fullscreen && madeAs.borderless) mainWindow.setPosition({0, 0});
            applyFrameRate();
            scripts.setModuleFolder(info.scripts);
            subscribeToWindowEvents();
        }

        virtual ~App() {
            // the scenes and their worlds first, while everything they hold things from is
            // still there (a game's own members go even before this; see clearScenes)
            sceneManager.clear();
            worldBox.getWorlds().clear();
            (void)settings.save(); // a failure is logged
            log::info("{} shut down", info.name);
        }

        App(const App&) = delete;
        App& operator=(const App&) = delete;

        // Runs the main loop until the window closes or requestClose(); anything thrown out
        // of it is logged instead of ending the program.
        void run() {
            try {
                start();
                sf::Clock clock;
                while (mainWindow.isOpen()) {
                    const sf::Time elapsed = clock.restart();
                    handleEvents();
                    if (closeRequested) break;
                    frame(elapsed);
                }
            } catch (const std::exception& error) {
                log::error("Unhandled exception, the game is closing: {}", error.what());
            } catch (...) {
                log::error("Unhandled non-standard exception, the game is closing");
            }
            // gone from the screen at once; the window and its OpenGL context close with the App
            mainWindow.setVisible(false);
        }

        // the loop stops after the current frame
        void requestClose() { closeRequested = true; }

        // Shows the window settings as they are now: fullscreen on or off (or borderless)
        // makes the window anew (then windowRecreated()), a windowed size resizes it, and
        // vsync and the frame limit apply. Call it between frames, not while drawing.
        void applyWindow() {
            const auto& wanted = windowSettings();
            const bool remake = wanted.fullscreen != madeAs.fullscreen ||
                                (wanted.fullscreen && wanted.borderless != madeAs.borderless);
            if (remake) {
                const bool windowed = !wanted.fullscreen;
                makeWindow();
                if (windowed) centerWindow();
                log::info("Window made anew: {}x{}{}", mainWindow.getSize().x, mainWindow.getSize().y,
                          wanted.fullscreen ? (wanted.borderless ? ", borderless" : ", fullscreen") : "");
                windowRecreated();
            } else if (!wanted.fullscreen && mainWindow.getSize() != windowSize()) {
                mainWindow.setSize(windowSize());
                mainWindow.setView(core::pixelView(sf::Vector2f(mainWindow.getSize())));
                centerWindow();
            }
            applyFrameRate();
        }

        // Window sizes to offer for a windowed window, the biggest first: the screen's
        // modes that fit on the desktop and are at least the minimum, the desktop's own
        // among them.
        [[nodiscard]] std::vector<sf::Vector2u> windowSizes() const {
            const auto desktop = sf::VideoMode::getDesktopMode().size;
            std::vector<sf::Vector2u> sizes{desktop};
            const auto fits = [&](const sf::Vector2u size) {
                return size.x >= info.minimumWindow.x && size.y >= info.minimumWindow.y && size.x <= desktop.x &&
                       size.y <= desktop.y;
            };
            for (const auto& mode : sf::VideoMode::getFullscreenModes()) {
                if (fits(mode.size) && std::ranges::find(sizes, mode.size) == sizes.end()) sizes.push_back(mode.size);
            }
            // a screen that lists no modes: the usual ones that fit
            if (sizes.size() == 1) {
                for (const sf::Vector2u size : {sf::Vector2u{1280, 720}, sf::Vector2u{1600, 900}, sf::Vector2u{1920, 1080}}) {
                    if (fits(size) && std::ranges::find(sizes, size) == sizes.end()) sizes.push_back(size);
                }
            }
            std::ranges::sort(sizes, [](const sf::Vector2u a, const sf::Vector2u b) {
                return a.x != b.x ? a.x > b.x : a.y > b.y;
            });
            return sizes;
        }

        // F5: before/afterReload around the scripts run again and every shader recompiled
        void reload() {
            log::info("Reloading Lua scripts and shaders");
            beforeReload();
            scripts.reloadAll();
            assetManager.reloadShaders();
            afterReload();
        }

        // A world for a scene: on the window and the render pipeline, with the engine's
        // services (the assets, audio and Lua state) and the game's (provideServices).
        std::shared_ptr<World> makeWorld(const WorldConfig& config = {}) {
            auto world = std::make_shared<World>(mainWindow, renderPipeline, config);
            auto& services = world->getServices();
            services.provide(assetManager);
            services.provide(audio);
            services.provide(scripts);
            provideServices(*world);
            return world;
        }

        // Destroys every scene and its world now. A game calls it first thing in its
        // destructor when its scenes hold things from its own members.
        void clearScenes() {
            sceneManager.clear();
            worldBox.getWorlds().clear();
        }

        [[nodiscard]] const AppInfo<Settings>& getInfo() const { return info; }
        sf::RenderWindow& getMainWindow() { return mainWindow; }
        scenes::SceneManager& getSceneManager() { return sceneManager; }
        // the current scene's world; nullptr when there is no scene
        [[nodiscard]] std::shared_ptr<World> getCurrentWorld() const {
            auto* currentScene = sceneManager.getCurrentScene();
            return currentScene ? currentScene->getWorld() : nullptr;
        }
        // achievements, stats, rich presence, the overlay (all quiet without Steam)
        platform::Steam& getSteam() { return *steam; }
        scripting::ScriptManager& getScripts() { return scripts; }
        EventBus& getEvents() { return events; }
        AssetManager& getAssetManager() { return assetManager; }
        audio::AudioManager& getAudio() { return audio; }
        graphics::RenderPipeline& getRenderPipeline() { return renderPipeline; }
        physics::OpenCLCollisionDetector& getCollisionDetector() { return collisionDetector; }
        saves::File<Settings>& getSettings() { return settings; }
        // where the settings keep the window (a default one when they keep none)
        WindowSettings& windowSettings() { return info.window ? info.window(settings.get()) : defaultWindow; }
        // folders under the save directory; all paths are empty if none could be made
        [[nodiscard]] const saves::SaveDirs& getSaveDirs() const { return saveDirs; }
        // the GPUs OpenGL could draw on, fastest first, and the one picked at start
        [[nodiscard]] const graphics::GpuSetup& getGpuSetup() const { return gpuSetup; }
        // the GPU OpenGL draws on, as its driver names it (GL_RENDERER)
        [[nodiscard]] const std::string& getRenderer() const { return openGl.renderer; }
    };
}

#endif //METEORSHIP_APP_H
