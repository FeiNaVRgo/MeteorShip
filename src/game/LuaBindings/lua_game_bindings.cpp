#include "LuaBindings/lua_game_bindings.h"
#include "LuaBindings/sol_optional_compat.h"

#include <stdexcept>
#include <string>

#include <sol/sol.hpp>

#include "Game.h"
#include "Graphics/AnimatedSprite.h"
#include "Graphics/RenderPipeline.h"
#include "LuaBindings/lua_effects_bindings.h"
#include "SceneLogic/SceneManager.h"
#include "SceneLogic/Scenes/SceneBase.h"
#include "Utility/AssetManager.h"
#include "Utility/Log.h"

namespace ms::scripting {
    void lua_game_bind(sol::state& lua, Game& game) {
        lua_effects_bind(lua, game); // the Light usertype and the effects table
        lua_inventory_bind(lua);
        lua_component_bind(lua);
        lua_ecs_bind(lua, game);
        lua_event_bind(lua);
        lua_world_bind(lua);

        lua.new_usertype<scene_logic::scenes::SceneBase>("Scene", sol::no_constructor,
            "name", sol::property(&scene_logic::scenes::SceneBase::getName),
            "world", sol::property(&scene_logic::scenes::SceneBase::getWorld));
        lua.new_usertype<scene_logic::SceneManager>("SceneManager", sol::no_constructor,
            "change_scene", &scene_logic::SceneManager::changeScene,
            "current_scene", sol::property(&scene_logic::SceneManager::getCurrentScene));

        lua.new_usertype<utility::AssetManager>("AssetManager", sol::no_constructor,
            "load_assets", &utility::AssetManager::loadAssets,
            "get_texture", [](utility::AssetManager& assets, const std::string& name) -> sf::Texture& {
                const auto it = assets.textureMap.find(name);
                if (it == assets.textureMap.end()) throw std::runtime_error("unknown texture asset: " + name);
                return it->second;
            },
            "get_animated_sprite", [](utility::AssetManager& assets, const std::string& name) -> graphics::AnimatedSprite& {
                const auto it = assets.spriteMap.find(name);
                if (it == assets.spriteMap.end()) throw std::runtime_error("unknown animated sprite asset: " + name);
                return it->second;
            });

        // live post-processing knobs, e.g. game.render.bloom_intensity = 1.5 in the console
        lua.new_usertype<graphics::RenderPipeline::Settings>("RenderSettings", sol::no_constructor,
            "bloom", &graphics::RenderPipeline::Settings::bloom,
            "bloom_intensity", &graphics::RenderPipeline::Settings::bloomIntensity,
            "emissive_strength", &graphics::RenderPipeline::Settings::emissiveStrength,
            "vignette", &graphics::RenderPipeline::Settings::vignette,
            "lighting", &graphics::RenderPipeline::Settings::lighting,
            "ambient", &graphics::RenderPipeline::Settings::ambient,
            "ambient_color", &graphics::RenderPipeline::Settings::ambientColor,
            "scatter", &graphics::RenderPipeline::Settings::scatter,
            "background_light", &graphics::RenderPipeline::Settings::backgroundLight,
            "background_color", &graphics::RenderPipeline::Settings::backgroundColor,
            "glow_strength", &graphics::RenderPipeline::Settings::emissiveStrength,
            "normal_maps", &graphics::RenderPipeline::Settings::normalMaps,
            "normal_strength", &graphics::RenderPipeline::Settings::normalStrength,
            "light_height", &graphics::RenderPipeline::Settings::lightHeight,
            "sun_color", &graphics::RenderPipeline::Settings::sunColor,
            "sun_intensity", &graphics::RenderPipeline::Settings::sunIntensity,
            "sun_angle", &graphics::RenderPipeline::Settings::sunAngle,
            "sun_height", &graphics::RenderPipeline::Settings::sunHeight,
            "screen_effects", &graphics::RenderPipeline::Settings::screenEffects);

        lua.new_usertype<Game>("Game", sol::no_constructor,
            "render", sol::property([](Game& game) { return &game.getRenderPipeline().settings; }),
            "main_window", sol::property(&Game::getMainWindow),
            "event_handler", sol::property(&Game::getEvents),
            "asset_manager", sol::property(&Game::getAssetManager),
            "scene_manager", sol::property(&Game::getSceneManager),
            "world", sol::property(&Game::getCurrentWorld),
            "request_close", &Game::requestClose,
            "update", &Game::update);

        auto componentTypes = lua.create_named_table("components");
        componentTypes["BehaviorTree"] = lua.get<sol::object>("BehaviorTree");
        componentTypes["BoundingBox"] = lua.get<sol::object>("BoundingBox");
        componentTypes["CollisionShape"] = lua.get<sol::object>("CollisionShape");
        componentTypes["DamageAmount"] = lua.get<sol::object>("DamageAmount");
        componentTypes["Drawable"] = lua.get<sol::object>("DrawableComponent");
        componentTypes["Enemy"] = lua.get<sol::object>("Enemy");
        componentTypes["EnemyWeapons"] = lua.get<sol::object>("EnemyWeapons");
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
        logTable["info"] = [](const std::string& message) { logging::info("[lua] {}", message); };
        logTable["warn"] = [](const std::string& message) { logging::warn("[lua] {}", message); };
        logTable["error"] = [](const std::string& message) { logging::error("[lua] {}", message); };
        lua["game"] = &game;
    }
}
