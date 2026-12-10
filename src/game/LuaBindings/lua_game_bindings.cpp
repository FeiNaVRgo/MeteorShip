#include "game/LuaBindings/lua_game_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <optional>
#include <stdexcept>
#include <string>

#include <sol/sol.hpp>
#include <SFML/Graphics/Image.hpp>

#include "game/Game.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Graphics/RenderPipeline.h"
#include "game/LuaBindings/lua_effects_bindings.h"
#include "game/LuaBindings/lua_pilot_bindings.h"
#include "game/LuaBindings/lua_save_bindings.h"
#include "game/Scripting/Unlocks.h"
#include "game/SceneLogic/SceneManager.h"
#include "game/SceneLogic/Scenes/SceneBase.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/Log.h"

namespace ms::scripting {
    void lua_game_bind(sol::state& lua, Game& game) {
        lua_effects_bind(lua, game); // the Light usertype and the effects table
        lua_inventory_bind(lua);
        lua_component_bind(lua);
        lua_ecs_bind(lua, game);
        lua_event_bind(lua);
        lua_world_bind(lua);
        lua_pilot_bind(lua);   // pilots.define and what a pilot's functions get
        lua_save_bind(lua);    // unlocks.rule and SaveFile

        lua.new_usertype<scene_logic::scenes::SceneBase>("Scene", sol::no_constructor,
            "name", sol::property(&scene_logic::scenes::SceneBase::getName),
            "world", sol::property(&scene_logic::scenes::SceneBase::getWorld));
        lua.new_usertype<scene_logic::SceneManager>("SceneManager", sol::no_constructor,
            "change_scene", &scene_logic::SceneManager::changeScene,
            "current_scene", sol::property(&scene_logic::SceneManager::getCurrentScene));

        lua.new_usertype<engine::utility::AssetManager>("AssetManager", sol::no_constructor,
            "load_assets", &engine::utility::AssetManager::loadAssets,
            "get_texture", [](engine::utility::AssetManager& assets, const std::string& name) -> sf::Texture& {
                const auto it = assets.textureMap.find(name);
                if (it == assets.textureMap.end()) throw std::runtime_error("unknown texture asset: " + name);
                return it->second;
            },
            "get_animated_sprite", [](engine::utility::AssetManager& assets, const std::string& name) -> engine::graphics::AnimatedSprite& {
                const auto it = assets.spriteMap.find(name);
                if (it == assets.spriteMap.end()) throw std::runtime_error("unknown animated sprite asset: " + name);
                return it->second;
            },
            // add_sprite(name, image [, normal_map = true]): an sf.Image as a sprite named
            // `name`, for an "icon" or "sprite" in a definition loaded after it
            "add_sprite", [](engine::utility::AssetManager& assets, const std::string& name, const sf::Image& image,
                             const sol::optional<bool> normalMap) {
                (void)assets.addSprite(name, image, normalMap.value_or(true));
            });

        // live post-processing knobs, e.g. game.render.bloom_intensity = 1.5 in the console
        lua.new_usertype<engine::graphics::RenderPipeline::Settings>("RenderSettings", sol::no_constructor,
            "bloom", &engine::graphics::RenderPipeline::Settings::bloom,
            "bloom_intensity", &engine::graphics::RenderPipeline::Settings::bloomIntensity,
            "emissive_strength", &engine::graphics::RenderPipeline::Settings::emissiveStrength,
            "vignette", &engine::graphics::RenderPipeline::Settings::vignette,
            "lighting", &engine::graphics::RenderPipeline::Settings::lighting,
            "ambient", &engine::graphics::RenderPipeline::Settings::ambient,
            "ambient_color", &engine::graphics::RenderPipeline::Settings::ambientColor,
            "scatter", &engine::graphics::RenderPipeline::Settings::scatter,
            "background_light", &engine::graphics::RenderPipeline::Settings::backgroundLight,
            "background_color", &engine::graphics::RenderPipeline::Settings::backgroundColor,
            "glow_strength", &engine::graphics::RenderPipeline::Settings::emissiveStrength,
            "normal_maps", &engine::graphics::RenderPipeline::Settings::normalMaps,
            "normal_strength", &engine::graphics::RenderPipeline::Settings::normalStrength,
            "light_height", &engine::graphics::RenderPipeline::Settings::lightHeight,
            "sun_color", &engine::graphics::RenderPipeline::Settings::sunColor,
            "sun_intensity", &engine::graphics::RenderPipeline::Settings::sunIntensity,
            "sun_angle", &engine::graphics::RenderPipeline::Settings::sunAngle,
            "sun_height", &engine::graphics::RenderPipeline::Settings::sunHeight,
            "screen_effects", &engine::graphics::RenderPipeline::Settings::screenEffects,
            "contrast", &engine::graphics::RenderPipeline::Settings::contrast,
            "saturation", &engine::graphics::RenderPipeline::Settings::saturation,
            "brightness", &engine::graphics::RenderPipeline::Settings::brightness,
            "tint", &engine::graphics::RenderPipeline::Settings::tint,
            "pixel_size", &engine::graphics::RenderPipeline::Settings::pixelSize);

        // what the next run is (the menus set it; a script can too, then change to "main"):
        // save file and slot numbered from 1 like their files, 0 for a run that isn't saved
        lua.new_usertype<scene_logic::RunSetup>("RunSetup", sol::no_constructor,
            "pilot", &scene_logic::RunSetup::pilot,
            "profile", sol::property([](const scene_logic::RunSetup& setup) { return setup.profile + 1; },
                                     [](scene_logic::RunSetup& setup, const int number) { setup.profile = number - 1; }),
            "slot", sol::property([](const scene_logic::RunSetup& setup) { return setup.slot + 1; },
                                  [](scene_logic::RunSetup& setup, const int number) { setup.slot = number - 1; }),
            "resume", &scene_logic::RunSetup::resume);

        lua.new_usertype<Game>("Game", sol::no_constructor,
            "run_setup", sol::property([](Game& game) { return &game.getRunSetup(); }),
            // the save file the run (or the menus) are in; nil without one
            "profile", sol::property([](Game& game) -> std::optional<SaveFileRef> {
                auto& profiles = game.getProfiles();
                const int index = game.getRunSetup().profile >= 0 ? game.getRunSetup().profile : profiles.selected();
                if (!profiles.get(index)) return std::nullopt;
                return SaveFileRef{.profiles = &profiles, .index = index};
            }),
            "render", sol::property([](Game& game) { return &game.getRenderPipeline().settings; }),
            "main_window", sol::property(&Game::getMainWindow),
            "event_handler", sol::property(&Game::getEvents),
            "asset_manager", sol::property(&Game::getAssetManager),
            "scene_manager", sol::property(&Game::getSceneManager),
            "world", sol::property(&Game::getCurrentWorld),
            "request_close", &Game::requestClose);

        auto componentTypes = lua.create_named_table("components");
        componentTypes["BehaviorTree"] = lua.get<sol::object>("BehaviorTree");
        componentTypes["BoundingBox"] = lua.get<sol::object>("BoundingBox");
        componentTypes["CollisionShape"] = lua.get<sol::object>("CollisionShape");
        componentTypes["DamageAmount"] = lua.get<sol::object>("DamageAmount");
        componentTypes["Drawable"] = lua.get<sol::object>("DrawableComponent");
        componentTypes["Enemy"] = lua.get<sol::object>("Enemy");
        componentTypes["EnemyWeapons"] = lua.get<sol::object>("EnemyWeapons");
        componentTypes["Body"] = lua.get<sol::object>("Body");
        componentTypes["GravityLens"] = lua.get<sol::object>("GravityLens");
        componentTypes["GravityWell"] = lua.get<sol::object>("GravityWell");
        componentTypes["Horizon"] = lua.get<sol::object>("Horizon");
        componentTypes["Immovable"] = lua.get<sol::object>("Immovable");
        componentTypes["Health"] = lua.get<sol::object>("Health");
        componentTypes["Hitbox"] = lua.get<sol::object>("Hitbox");
        componentTypes["Player"] = lua.get<sol::object>("Player");
        componentTypes["Projectile"] = lua.get<sol::object>("Projectile");
        componentTypes["Rigidbody"] = lua.get<sol::object>("Rigidbody");
        componentTypes["Scene"] = lua.get<sol::object>("SceneComponent");
        componentTypes["Transform"] = lua.get<sol::object>("Transform");
        componentTypes["Light"] = lua.get<sol::object>("Light");
        componentTypes["TurretMountLayout"] = lua.get<sol::object>("TurretMountLayout");


        // log.info / log.warn / log.error write to game.log like the engine does
        auto logTable = lua.create_named_table("log");
        logTable["info"] = [](const std::string& message) { engine::logging::info("[lua] {}", message); };
        logTable["warn"] = [](const std::string& message) { engine::logging::warn("[lua] {}", message); };
        logTable["error"] = [](const std::string& message) { engine::logging::error("[lua] {}", message); };
        lua["game"] = &game;
    }
}
