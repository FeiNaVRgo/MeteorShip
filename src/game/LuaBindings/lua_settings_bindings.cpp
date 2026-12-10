// lua_settings_bind: see lua_settings_bindings.h
#include "game/LuaBindings/lua_settings_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Graphics/GpuChoice.h"
#include "engine/Utility/SaveState/Settings/SettingsData.h"
#include "game/Game.h"

namespace ms::scripting {
    namespace {
        using Graphics = engine::utility::SettingsData::Graphics;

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
    }

    void lua_settings_bind(sol::state& lua, Game& game) {
        lua.new_usertype<Graphics>("GraphicsSettings", sol::no_constructor,
            "bloom", &Graphics::bloom,
            "bloom_intensity", &Graphics::bloom_intensity,
            "vignette", &Graphics::vignette,
            "lighting", &Graphics::lighting,
            "ambient", &Graphics::ambient,
            "normal_maps", &Graphics::normal_maps,
            "normal_strength", &Graphics::normal_strength,
            "screen_effects", &Graphics::screen_effects);

        lua.new_usertype<SettingsAccess>("Settings", sol::no_constructor,
            "volume", sol::property(
                [](const SettingsAccess& access) { return access.game->getSettings()->audio.master_volume; },
                [](const SettingsAccess& access, const double volume) {
                    const double clamped = std::clamp(volume, 0.0, 1.0);
                    access.game->getSettings()->audio.master_volume = clamped;
                    access.game->getAudio().setMasterVolume(static_cast<float>(clamped));
                }),
            "graphics", sol::readonly_property(
                [](const SettingsAccess& access) -> Graphics& { return access.game->getSettings()->graphics; }),
            "apply_graphics", [](const SettingsAccess& access) { access.game->applyGraphicsSettings(); },
            "reset_graphics", [](const SettingsAccess& access) {
                auto& graphics = access.game->getSettings()->graphics;
                const auto gpu = graphics.gpu; // the DRAWING choice is on the other page
                graphics = Graphics{};
                graphics.gpu = gpu;
                access.game->applyGraphicsSettings();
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
                return engine::systems::OpenCLCollisionDetector::builtWithOpenCL();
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

        auto audio = lua.create_named_table("audio");
        audio.set_function("play", [&game](const std::string& name, const sol::optional<float> volume,
                                           const sol::optional<float> pitchJitter) {
            game.getAudio().play(name, volume.value_or(1.f), pitchJitter.value_or(0.05f));
        });
    }
}
