#include "game/Drawing/lua_effects_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include <sol/sol.hpp>

#include "engine/Graphics/Light.h"
#include "engine/Graphics/ShaderEffects.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "game/Drawing/Actions.h"
#include "game/Drawing/Effects.h"
#include "engine/Core/Reflection.h"
#include "engine/Scripting/lua_reflection.h"

namespace ms::drawing {
    namespace detail {
        inline engine::World& currentWorld(Game& game) {
            const auto world = game.getCurrentWorld();
            if (!world) throw std::runtime_error("effects: there is no world right now (not in a run)");
            return *world;
        }

        inline std::optional<engine::graphics::UniformValue> luaUniform(Game& game, const sol::object& value) {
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
        inline engine::graphics::ShaderEffect luaEffect(Game& game, engine::World& world, const std::string& name,
                                                const float defaultDuration, const sol::optional<sol::table>& options) {
            const float duration = options ? options->get_or("duration", defaultDuration) : defaultDuration;
            auto effect = drawing::makeShaderEffect(world, name, std::max(duration, 0.f));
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

    void lua_effects_bind(sol::state& lua, Game& game) {
        using namespace detail;
        engine::scripting::bind_reflected_enum<engine::graphics::LightFade>(lua, "LightFade");
        engine::scripting::new_reflected_usertype_snake_case<engine::graphics::Light>(lua, "Light", sol::constructors<sol::types<>>());

        auto effects = lua.create_named_table("effects");

        // Listeners live in Lua tables, so Actions.cpp can find them and F5 can clear
        // them before the scripts that made them run again.
        lua.script(R"(
            effects._listeners = {}
            effects._frame = {}
            effects._next = 0
            function effects.on(action, fn)
                effects._next = effects._next + 1
                local list = effects._listeners[action] or {}
                effects._listeners[action] = list
                list[effects._next] = fn
                return effects._next
            end
            function effects.every_frame(fn)
                effects._next = effects._next + 1
                effects._frame[effects._next] = fn
                return effects._next
            end
            function effects.off(id)
                effects._frame[id] = nil
                for _, list in pairs(effects._listeners) do list[id] = nil end
            end
        )");

        effects["screen_uniform"] = [&game](const int id, const std::string& uniform, const sol::object& value) {
            auto& pipeline = game.getRenderPipeline();
            const auto converted = detail::luaUniform(game, value);
            if (!converted) throw std::runtime_error("effects: uniform '" + uniform + "' has an unusable value");
            return pipeline.setScreenUniform(id, uniform, *converted);
        };

        effects["reload"] = [&game] {
            game.getAssetManager().reloadShaders();
            game.reloadEffects();
        };

        effects["trigger"] = [&game](const std::string& action, sol::optional<engine::ecs::Entity> entity,
                                     sol::optional<float> x, sol::optional<float> y) {
            std::optional<sf::Vector2f> position;
            if (x && y) position = sf::Vector2f(*x, *y);
            drawing::triggerAction(detail::currentWorld(game), action, entity.value_or(engine::ecs::NullEntity), position);
        };

        effects["shader"] = [&game](const engine::ecs::Entity entity, const std::string& name,
                                    sol::optional<sol::table> options) {
            auto& world = detail::currentWorld(game);
            return drawing::addEntityShader(world, entity, detail::luaEffect(game, world, name, 0.3f, options));
        };

        effects["material"] = [&game](const engine::ecs::Entity entity, const std::string& name,
                                      sol::optional<sol::table> options) {
            auto& world = detail::currentWorld(game);
            return drawing::setEntityMaterial(world, entity, detail::luaEffect(game, world, name, 0.f, options));
        };

        effects["material_uniform"] = [&game](const engine::ecs::Entity entity, const std::string& uniform,
                                              const sol::object& value) {
            auto& world = detail::currentWorld(game);
            auto* shaders = world.getECS().tryGetComponent<engine::graphics::ShaderEffects>(entity);
            if (!shaders || !shaders->material) return false;
            const auto converted = detail::luaUniform(game, value);
            if (!converted) throw std::runtime_error("effects: uniform '" + uniform + "' has an unusable value");
            shaders->material->setUniform(uniform, *converted);
            return true;
        };

        effects["clear"] = [&game](const engine::ecs::Entity entity) {
            drawing::clearEntityShaders(detail::currentWorld(game), entity);
        };

        effects["screen"] = [&game](const std::string& name, sol::optional<sol::table> options) {
            auto& world = detail::currentWorld(game);
            auto effect = detail::luaEffect(game, world, name, 0.5f, options);
            bool stack = false;
            if (options) {
                const sol::optional<float> x = (*options)["x"];
                const sol::optional<float> y = (*options)["y"];
                if (x && y) effect.worldCenter = sf::Vector2f(*x, *y);
                if (const sol::optional<engine::ecs::Entity> follow = (*options)["follow"]) effect.follow = *follow;
                stack = options->get_or("stack", false);
            }
            return drawing::addScreenShader(world, std::move(effect), stack);
        };

        effects["stop_screen"] = [&game](const int id) {
            return game.getRenderPipeline().removeScreenEffect(id);
        };

        effects["flash"] = [&game](const float x, const float y, sol::optional<sol::table> options) {
            engine::graphics::Light light{.intensity = 2.f, .radius = 150.f};
            float duration = 0.3f;
            if (options) {
                light.color = detail::luaColor((*options)["color"].get<sol::object>(), light.color);
                light.radius = options->get_or("radius", light.radius);
                light.intensity = options->get_or("intensity", light.intensity);
                light.flicker = options->get_or("flicker", light.flicker);
                duration = options->get_or("duration", duration);
                if (const sol::optional<std::string> fade = (*options)["fade"]) {
                    const auto parsed = engine::core::enumFromName<engine::graphics::LightFade>(*fade);
                    if (!parsed) throw std::runtime_error("effects.flash: fade must be quadratic, linear or none");
                    light.fade = *parsed;
                }
            }
            return drawing::flashLight(detail::currentWorld(game), {x, y}, light, duration);
        };

        effects["sprite"] = [&game](const std::string& name, const float x, const float y,
                                    sol::optional<sol::table> options) {
            const float scale = options ? options->get_or("scale", 1.f) : 1.f;
            const float glow = options ? options->get_or("glow", 1.f) : 1.f;
            drawing::spawnEffect(detail::currentWorld(game), name, {x, y}, scale, glow);
        };

        effects["sound"] = [&game](const std::string& name, sol::optional<float> volume) {
            drawing::playSound(detail::currentWorld(game), name, volume.value_or(1.f));
        };
    }
}
