#include "game/Lua/lua_game_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <optional>
#include <stdexcept>
#include <string>

#include <sol/sol.hpp>
#include <SFML/Graphics/Image.hpp>

#include "game/Game.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Graphics/RenderPipeline.h"
#include "game/Saves/UnlockRules.h"
#include "engine/Scenes/SceneManager.h"
#include "game/Scenes/SceneBase.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Core/Log.h"
#include "engine/Scripting/LuaBind.h"

namespace ms::lua {
    void lua_game_bind(sol::state& lua, Game& game) {
        using engine::scripting::bind_struct;
        lua.new_usertype<engine::scenes::Scene>("Scene", sol::no_constructor,
            "name", sol::property(&engine::scenes::Scene::getName),
            "world", sol::property(&engine::scenes::Scene::getWorld));
        lua.new_usertype<engine::scenes::SceneManager>("SceneManager", sol::no_constructor,
            "change_scene", &engine::scenes::SceneManager::changeScene,
            "current_scene", sol::property(&engine::scenes::SceneManager::getCurrentScene));

        lua.new_usertype<engine::assets::AssetManager>("AssetManager", sol::no_constructor,
            "load_assets", &engine::assets::AssetManager::loadAssets,
            "get_texture", [](engine::assets::AssetManager& assets, const std::string& name) -> sf::Texture& {
                const auto it = assets.textureMap.find(name);
                if (it == assets.textureMap.end()) throw std::runtime_error("unknown texture asset: " + name);
                return it->second;
            },
            "get_animated_sprite", [](engine::assets::AssetManager& assets, const std::string& name) -> engine::graphics::AnimatedSprite& {
                const auto it = assets.spriteMap.find(name);
                if (it == assets.spriteMap.end()) throw std::runtime_error("unknown animated sprite asset: " + name);
                return it->second;
            },
            // add_sprite(name, image [, normal_map = true]): an sf.Image as a sprite named
            // `name`, for an "icon" or "sprite" in a definition loaded after it
            "add_sprite", [](engine::assets::AssetManager& assets, const std::string& name, const sf::Image& image,
                             const sol::optional<bool> normalMap) {
                (void)assets.addSprite(name, image, normalMap.value_or(true));
            });

        // live post-processing knobs, e.g. game.render.bloom_intensity = 1.5 in the console
        bind_struct<engine::graphics::RenderPipeline::Settings>(lua, "RenderSettings", {}, sol::no_constructor);

        // what the next run is (the menus set it; a script can too, then change to "main"):
        // save file and slot numbered from 1 like their files, 0 for a run that isn't saved
        bind_struct<run::RunSetup>(lua, "RunSetup", {}, sol::no_constructor)
            .property("profile", [](const run::RunSetup& setup) { return setup.profile + 1; },
                      [](run::RunSetup& setup, const int number) { setup.profile = number - 1; })
            .property("slot", [](const run::RunSetup& setup) { return setup.slot + 1; },
                      [](run::RunSetup& setup, const int number) { setup.slot = number - 1; });

        lua.new_usertype<Game>("Game", sol::no_constructor,
            "run_setup", sol::property([](Game& game) { return &game.getRunSetup(); }),
            // the save file the run (or the menus) are in; nil without one
            "profile", sol::property([](Game& game) -> std::optional<saves::SaveFileRef> {
                auto& profiles = game.getProfiles();
                const int index = game.getRunSetup().profile >= 0 ? game.getRunSetup().profile : profiles.selected();
                if (!profiles.get(index)) return std::nullopt;
                return saves::SaveFileRef{.profiles = &profiles, .index = index};
            }),
            "render", sol::property([](Game& game) { return &game.getRenderPipeline().settings; }),
            // App's getters, through lambdas on Game: sol would want an App for its own members
            "main_window", sol::property([](Game& game) -> sf::RenderWindow& { return game.getMainWindow(); }),
            "event_handler", sol::property([](Game& game) -> engine::EventBus& { return game.getEvents(); }),
            "asset_manager", sol::property([](Game& game) -> engine::assets::AssetManager& { return game.getAssetManager(); }),
            "scene_manager", sol::property([](Game& game) -> engine::scenes::SceneManager& { return game.getSceneManager(); }),
            "world", sol::property([](const Game& game) { return game.getCurrentWorld(); }),
            "request_close", [](Game& game) { game.requestClose(); });

        // log.info / log.warn / log.error write to game.log like the engine does
        auto logTable = lua.create_named_table("log");
        logTable["info"] = [](const std::string& message) { engine::log::info("[lua] {}", message); };
        logTable["warn"] = [](const std::string& message) { engine::log::warn("[lua] {}", message); };
        logTable["error"] = [](const std::string& message) { engine::log::error("[lua] {}", message); };
        lua["game"] = &game;
    }
}
