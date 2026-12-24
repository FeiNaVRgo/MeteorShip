// lua_settings_bind: see lua_settings_bindings.h
#include "game/Screens/lua_settings_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Core/Log.h"
#include "engine/Graphics/GpuChoice.h"
#include "engine/Input/Bindings.h"
#include "engine/Scripting/LuaBind.h"
#include "game/Game.h"
#include "game/Saves/SettingsData.h"
#include "ui/Draw.h"

namespace ms::screens {
    namespace {
        using Data = saves::SettingsData;

        // the one `settings` object scripts see
        struct SettingsAccess {
            Game* game = nullptr;
        };

        // the drawing GPU the settings name, from 0; the fastest (0) when none matches
        int gpuIndex(Game& game) {
            const auto& gpus = game.getGpuSetup().gpus;
            const auto* gpu = engine::graphics::resolveGpu(gpus, game.getSettings()->graphics.gpu);
            return gpu ? static_cast<int>(gpu - gpus.data()) : 0;
        }

        // one part of the settings back to its defaults, shown at once; false for no such part
        bool reset(Game& game, const std::string& part) {
            auto& data = *game.getSettings().operator->();
            if (part == "graphics") {
                const auto gpu = data.graphics.gpu; // which GPU draws takes a restart: kept
                data.graphics = Data::Graphics{};
                data.graphics.gpu = gpu;
                game.applyGraphicsSettings();
            } else if (part == "window") {
                game.windowSettings() = engine::app::WindowSettings{};
                game.applyWindow();
            } else if (part == "audio") {
                data.audio = Data::Audio{};
                game.applyAudioSettings();
            } else if (part == "gameplay") {
                data.gameplay = Data::Gameplay{};
            } else if (part == "map") {
                data.map = Data::Map{};
            } else if (part == "display") {
                data.display = Data::Display{};
                game.applyDisplaySettings();
            } else if (part == "controls") {
                game.getControls().reset();
            } else {
                return false;
            }
            return true;
        }
    }

    void lua_settings_bind(sol::state& lua, Game& game) {
        // each part's fields by their names in settings.json
        using engine::scripting::bind_struct;
        bind_struct<Data::Graphics>(lua, "GraphicsSettings", {}, sol::no_constructor);
        bind_struct<engine::app::WindowSettings>(lua, "WindowSettings", {}, sol::no_constructor);
        bind_struct<Data::Audio>(lua, "AudioSettings", {}, sol::no_constructor);
        bind_struct<Data::Gameplay>(lua, "GameplaySettings", {}, sol::no_constructor);
        bind_struct<Data::Map>(lua, "MapSettings", {}, sol::no_constructor);
        bind_struct<Data::Display>(lua, "DisplaySettings", {}, sol::no_constructor);

        lua.new_usertype<SettingsAccess>("Settings", sol::no_constructor,
            "volume", sol::property(
                [](const SettingsAccess& access) { return access.game->getSettings()->audio.master_volume; },
                [](const SettingsAccess& access, const double volume) {
                    access.game->getSettings()->audio.master_volume = std::clamp(volume, 0.0, 1.0);
                    access.game->applyAudioSettings();
                }),
            "graphics", sol::readonly_property(
                [](const SettingsAccess& access) -> Data::Graphics& { return access.game->getSettings()->graphics; }),
            "window", sol::readonly_property(
                [](const SettingsAccess& access) -> engine::app::WindowSettings& { return access.game->windowSettings(); }),
            "audio", sol::readonly_property(
                [](const SettingsAccess& access) -> Data::Audio& { return access.game->getSettings()->audio; }),
            "gameplay", sol::readonly_property(
                [](const SettingsAccess& access) -> Data::Gameplay& { return access.game->getSettings()->gameplay; }),
            "map", sol::readonly_property(
                [](const SettingsAccess& access) -> Data::Map& { return access.game->getSettings()->map; }),
            "display", sol::readonly_property(
                [](const SettingsAccess& access) -> Data::Display& { return access.game->getSettings()->display; }),
            "apply_graphics", [](const SettingsAccess& access) { access.game->applyGraphicsSettings(); },
            "apply_window", [](const SettingsAccess& access) { access.game->applyWindow(); },
            "apply_audio", [](const SettingsAccess& access) { access.game->applyAudioSettings(); },
            "apply_display", [](const SettingsAccess& access) { access.game->applyDisplaySettings(); },
            "reset", [](const SettingsAccess& access, const std::string& part) { return reset(*access.game, part); },
            "reset_graphics", [](const SettingsAccess& access) { (void)reset(*access.game, "graphics"); },
            "save", [](const SettingsAccess& access) {
                const auto saved = access.game->getSettings().save();
                if (!saved) engine::log::warn("Settings: {}", saved.error());
                return saved.has_value();
            },
            "window_sizes", [](const SettingsAccess& access, sol::this_state state) {
                sol::state_view view(state);
                auto list = view.create_table();
                for (const auto size : access.game->windowSizes()) {
                    list.add(view.create_table_with("width", size.x, "height", size.y));
                }
                return list;
            },
            "gpus", [](const SettingsAccess& access) {
                std::vector<std::string> names;
                for (const auto& gpu : access.game->getGpuSetup().gpus) names.push_back(gpu.name);
                return sol::as_table(names);
            },
            "gpu", sol::property(
                [](const SettingsAccess& access) { return gpuIndex(*access.game) + 1; },
                [](const SettingsAccess& access, const int number) {
                    const auto& gpus = access.game->getGpuSetup().gpus;
                    if (number < 1 || static_cast<std::size_t>(number) > gpus.size()) return;
                    // the fastest is kept as "fastest", so another machine picks its own
                    access.game->getSettings()->graphics.gpu =
                        number == 1 ? std::string("fastest") : gpus[static_cast<std::size_t>(number - 1)].pciAddress;
                }),
            "renderer", sol::readonly_property([](const SettingsAccess& access) {
                // "NVIDIA GeForce RTX 3060 Laptop GPU/PCIe/SSE2": the name is what comes before the bus
                const auto& renderer = access.game->getRenderer();
                return renderer.substr(0, renderer.find('/'));
            }),
            "restart_needed", sol::readonly_property([](const SettingsAccess& access) {
                // the window is drawn on the GPU picked at start; another one takes a restart
                const auto& setup = access.game->getGpuSetup();
                const auto* wanted = engine::graphics::resolveGpu(setup.gpus, access.game->getSettings()->graphics.gpu);
                return wanted && !setup.chosen.empty() && wanted->pciAddress != setup.chosen;
            }),
            "opencl", sol::readonly_property([](const SettingsAccess&) {
                return engine::physics::OpenCLCollisionDetector::builtWithOpenCL();
            }),
            "collision_gpus", [](const SettingsAccess& access) {
                return sol::as_table(access.game->getCollisionDetector().getAvailableDeviceNames());
            },
            "collision", sol::property(
                [](const SettingsAccess& access) { return access.game->getCollisionDetector().activeIndex() + 1; },
                [](const SettingsAccess& access, const int number) {
                    auto& detector = access.game->getCollisionDetector();
                    auto& backend = access.game->getSettings()->collision.backend;
                    if (number <= 0) {
                        detector.useCpu();
                        backend = "cpu";
                    } else if (detector.selectDevice(static_cast<std::size_t>(number - 1))) {
                        backend = detector.activeName();
                    }
                }));
        lua["settings"] = SettingsAccess{&game};

        // the player's keys and buttons (game/Ship/Controls.h)
        auto controls = lua.create_named_table("controls");
        controls.set_function("list", [&game](sol::this_state state) {
            sol::state_view view(state);
            auto list = view.create_table();
            for (const auto& action : game.getControls().list()) list.add(action.id);
            return list;
        });
        controls.set_function("input", [&game](const std::string& action) -> sol::optional<std::string> {
            const auto input = game.getControls().input(action);
            if (!input) return sol::nullopt;
            return engine::input::inputName(*input);
        });
        controls.set_function("label", [](const std::string& name) { return ui::draw::keyName(name); });
        controls.set_function("is_input", [](const std::string& name) { return engine::input::parseInput(name).has_value(); });
        controls.set_function("bind", [&game](const std::string& action, const std::string& name) -> std::tuple<bool, sol::optional<std::string>> {
            const auto input = engine::input::parseInput(name);
            if (!input || !game.getControls().input(action)) return {false, sol::nullopt};
            const auto swapped = game.getControls().bind(action, *input);
            return {true, swapped ? sol::optional<std::string>(*swapped) : sol::nullopt};
        });
        controls.set_function("reset", [&game] { game.getControls().reset(); });
        // held for the world: not while it was pressed onto a view or typed into the console
        controls.set_function("is_down", [&game](const std::string& action) {
            const auto input = game.getControls().input(action);
            return input && game.getInput().isDown(*input);
        });

        auto audio = lua.create_named_table("audio");
        audio.set_function("play", [&game](const std::string& name, const sol::optional<float> volume,
                                           const sol::optional<float> pitchJitter) {
            game.getAudio().play(name, volume.value_or(1.f), pitchJitter.value_or(0.05f));
        });
    }
}
