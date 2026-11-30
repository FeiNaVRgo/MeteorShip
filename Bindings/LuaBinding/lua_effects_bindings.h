#ifndef METEORSHIP_LUA_EFFECTS_BINDINGS_H
#define METEORSHIP_LUA_EFFECTS_BINDINGS_H

// Lua's `effects` table: shaders on entities and on the screen, flashes of light, and
// triggering actions (see SHADERS.md). Every call works on the current world and
// throws when there is none (in the menus).
//
//   effects.trigger(action, entity_or_nil [, x, y])
//   effects.shader(entity, name [, { duration = 0.3, uniforms = { ... } }])  -> bool
//   effects.material(entity, name [, { uniforms = { ... } }])               -> bool
//   effects.material_uniform(entity, uniform, value)                        -> bool
//   effects.clear(entity)
//   effects.screen(name [, { duration = 0.5, x = .., y = .., stack = false, uniforms = { ... } }]) -> id
//   effects.stop_screen(id)
//   effects.flash(x, y [, { color = Color(..) or {r, g, b}, radius = 150, intensity = 2,
//                           duration = 0.3, flicker = 0 }])                  -> entity
//
// A uniform value is a number, {x, y}, {x, y, z}, {x, y, z, w}, a Vector2f, a Color
// (sent as 0..1 rgba) or the name of a texture.

#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include <sol/sol.hpp>

#include "Components/Light.h"
#include "Components/ShaderEffects.h"
#include "ECS/World.h"
#include "Game.h"
#include "Systems/Drawing/Actions.h"
#include "lua_reflection.h"

namespace ms::scripting {
    namespace detail {
        inline World& currentWorld(Game& game) {
            const auto world = game.getCurrentWorld();
            if (!world) throw std::runtime_error("effects: there is no world right now (not in a run)");
            return *world;
        }

        inline std::optional<graphics::UniformValue> luaUniform(Game& game, const sol::object& value) {
            switch (value.get_type()) {
                case sol::type::number:
                    return value.as<float>();
                case sol::type::string: {
                    const auto name = value.as<std::string>();
                    const auto* texture = game.getAssetManager().findTexture(name);
                    if (!texture) throw std::runtime_error("effects: no texture '" + name + "'");
                    return texture;
                }
                case sol::type::table: {
                    const sol::table table = value.as<sol::table>();
                    const auto at = [&table](const int index) { return table.get_or(index, 0.f); };
                    switch (table.size()) {
                        case 2: return sf::Vector2f(at(1), at(2));
                        case 3: return sf::Vector3f(at(1), at(2), at(3));
                        case 4: return sf::Glsl::Vec4(at(1), at(2), at(3), at(4));
                        default: break;
                    }
                    break;
                }
                case sol::type::userdata:
                    if (value.is<sf::Color>()) {
                        const auto color = value.as<sf::Color>();
                        return sf::Glsl::Vec4(color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f);
                    }
                    if (value.is<sf::Vector2f>()) return value.as<sf::Vector2f>();
                    break;
                default:
                    break;
            }
            return std::nullopt;
        }

        // the named shader with options.duration and options.uniforms
        inline graphics::ShaderEffect luaEffect(Game& game, World& world, const std::string& name,
                                                const float defaultDuration, const sol::optional<sol::table>& options) {
            const float duration = options ? options->get_or("duration", defaultDuration) : defaultDuration;
            auto effect = systems::makeShaderEffect(world, name, std::max(duration, 0.f));
            if (!options) return effect;
            if (const sol::optional<sol::table> uniforms = (*options)["uniforms"]) {
                for (const auto& [key, value] : *uniforms) {
                    const auto uniformName = key.as<std::string>();
                    const auto converted = luaUniform(game, value);
                    if (!converted) throw std::runtime_error("effects: uniform '" + uniformName + "' has an unusable value");
                    effect.setUniform(uniformName, *converted);
                }
            }
            return effect;
        }

        inline sf::Color luaColor(const sol::object& value, const sf::Color fallback) {
            if (value.is<sf::Color>()) return value.as<sf::Color>();
            if (value.get_type() == sol::type::table) {
                const sol::table table = value.as<sol::table>();
                const auto channel = [&table](const int index, const int otherwise) {
                    return static_cast<std::uint8_t>(std::clamp(table.get_or(index, otherwise), 0, 255));
                };
                return {channel(1, 255), channel(2, 255), channel(3, 255), channel(4, 255)};
            }
            return fallback;
        }
    }

    inline void lua_effects_bind(sol::state& lua, Game& game) {
        using namespace detail;
        new_reflected_usertype_snake_case<components::Light>(lua, "Light", sol::constructors<sol::types<>>());

        auto effects = lua.create_named_table("effects");

        effects["trigger"] = [&game](const std::string& action, sol::optional<ecs::Entity> entity,
                                     sol::optional<float> x, sol::optional<float> y) {
            std::optional<sf::Vector2f> position;
            if (x && y) position = sf::Vector2f(*x, *y);
            systems::triggerAction(currentWorld(game), action, entity.value_or(ecs::NullEntity), position);
        };

        effects["shader"] = [&game](const ecs::Entity entity, const std::string& name,
                                    sol::optional<sol::table> options) {
            auto& world = currentWorld(game);
            return systems::addEntityShader(world, entity, luaEffect(game, world, name, 0.3f, options));
        };

        effects["material"] = [&game](const ecs::Entity entity, const std::string& name,
                                      sol::optional<sol::table> options) {
            auto& world = currentWorld(game);
            return systems::setEntityMaterial(world, entity, luaEffect(game, world, name, 0.f, options));
        };

        effects["material_uniform"] = [&game](const ecs::Entity entity, const std::string& uniform,
                                              const sol::object& value) {
            auto& world = currentWorld(game);
            auto* shaders = world.getECS().tryGetComponent<components::ShaderEffects>(entity);
            if (!shaders || !shaders->material) return false;
            const auto converted = luaUniform(game, value);
            if (!converted) throw std::runtime_error("effects: uniform '" + uniform + "' has an unusable value");
            shaders->material->setUniform(uniform, *converted);
            return true;
        };

        effects["clear"] = [&game](const ecs::Entity entity) {
            systems::clearEntityShaders(currentWorld(game), entity);
        };

        effects["screen"] = [&game](const std::string& name, sol::optional<sol::table> options) {
            auto& world = currentWorld(game);
            auto effect = luaEffect(game, world, name, 0.5f, options);
            bool stack = false;
            if (options) {
                const sol::optional<float> x = (*options)["x"];
                const sol::optional<float> y = (*options)["y"];
                if (x && y) effect.worldCenter = sf::Vector2f(*x, *y);
                stack = options->get_or("stack", false);
            }
            return systems::addScreenShader(world, std::move(effect), stack);
        };

        effects["stop_screen"] = [&game](const int id) {
            return game.getRenderPipeline().removeScreenEffect(id);
        };

        effects["flash"] = [&game](const float x, const float y, sol::optional<sol::table> options) {
            components::Light light{.intensity = 2.f, .radius = 150.f};
            float duration = 0.3f;
            if (options) {
                light.color = luaColor((*options)["color"].get<sol::object>(), light.color);
                light.radius = options->get_or("radius", light.radius);
                light.intensity = options->get_or("intensity", light.intensity);
                light.flicker = options->get_or("flicker", light.flicker);
                duration = options->get_or("duration", duration);
            }
            return systems::flashLight(currentWorld(game), {x, y}, light, duration);
        };
    }
}

#endif //METEORSHIP_LUA_EFFECTS_BINDINGS_H
