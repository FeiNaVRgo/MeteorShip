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
#include "game/Drawing/Bolt.h"
#include "game/Drawing/Effects.h"
#include "game/Drawing/ScriptAction.h"
#include "engine/Core/Reflection.h"
#include "engine/Scripting/LuaBind.h"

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

        // effects.shader's and effects.material's options
        struct ShaderOptions {
            std::optional<float> duration;    // seconds; each call has its own default
            std::optional<sol::table> uniforms; // name -> number, {x, y[, z[, w]]}, texture name, sf.Color
        };

        // effects.screen's options
        struct ScreenOptions {
            std::optional<float> duration;
            std::optional<sol::table> uniforms;
            std::optional<float> x, y;               // its centre in the world
            std::optional<engine::ecs::Entity> follow; // an entity its centre follows
            bool stack = false;                      // alongside a running copy instead of restarting it
        };

        // effects.flash's options
        struct FlashOptions {
            sf::Color color = engine::graphics::Light{}.color;
            float radius = 150.f;
            float intensity = 2.f;
            float flicker = engine::graphics::Light{}.flicker;
            float duration = 0.3f;
            engine::graphics::LightFade fade = engine::graphics::Light{}.fade;
        };

        // effects.sprite's options
        struct SpriteOptions {
            float scale = 1.f;
            float glow = 1.f;
        };

        // the named shader running for `duration` seconds with these uniforms
        inline engine::graphics::ShaderEffect luaEffect(Game& game, engine::World& world, const std::string& name,
                                                const float duration, const std::optional<sol::table>& uniforms) {
            auto effect = drawing::makeShaderEffect(world, name, std::max(duration, 0.f));
            if (uniforms) {
                for (const auto& [key, value] : *uniforms) {
                    const auto uniformName = key.as<std::string>();
                    const auto converted = luaUniform(game, value);
                    if (!converted) throw std::runtime_error("effects: uniform '" + uniformName + "' has an unusable value");
                    effect.setUniform(uniformName, *converted);
                }
            }
            return effect;
        }

    }

    void lua_effects_bind(sol::state& lua, Game& game) {
        using namespace detail;
        engine::scripting::bind_reflected_enum<engine::graphics::LightFade>(lua, "LightFade");

        auto effects = lua.create_named_table("effects");

        // Frame hooks live in a Lua table, so Actions.cpp can find them and F5 can clear
        // them before the scripts that made them run again.
        lua.script(R"(
            effects._frame = {}
            effects._next = 0
            function effects.every_frame(fn)
                effects._next = effects._next + 1
                effects._frame[effects._next] = fn
                return effects._next
            end
            function effects.off(id)
                effects._frame[id] = nil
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

        // effects.trigger(list [, entity [, x, y]]): plays the effect list now, on the entity
        // (its own "effects" first), at x, y or else where the entity is
        effects["trigger"] = [&game](const std::string& list, sol::optional<engine::ecs::Entity> entity,
                                     sol::optional<float> x, sol::optional<float> y) {
            detail::currentWorld(game).raise(ScriptAction{.action = engine::core::Name(list),
                                                          .entity = entity.value_or(engine::ecs::NullEntity),
                                                          .position = x && y ? sf::Vector2f(*x, *y) : sf::Vector2f{},
                                                          .placed = x && y});
        };

        // effects.shader(entity, name [, {duration = 0.3, uniforms}])
        effects["shader"] = [&game](const engine::ecs::Entity entity, const std::string& name,
                                    const sol::optional<sol::table> options) {
            auto& world = detail::currentWorld(game);
            const auto chosen = engine::scripting::read_options<ShaderOptions>(options, "effects.shader");
            return drawing::addEntityShader(world, entity, luaEffect(game, world, name, chosen.duration.value_or(0.3f), chosen.uniforms));
        };

        // effects.material(entity, name [, {uniforms}]): a shader the entity keeps
        effects["material"] = [&game](const engine::ecs::Entity entity, const std::string& name,
                                      const sol::optional<sol::table> options) {
            auto& world = detail::currentWorld(game);
            const auto chosen = engine::scripting::read_options<ShaderOptions>(options, "effects.material");
            return drawing::setEntityMaterial(world, entity, luaEffect(game, world, name, chosen.duration.value_or(0.f), chosen.uniforms));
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

        // effects.screen(name [, {duration = 0.5, uniforms, x, y, follow, stack}])
        effects["screen"] = [&game](const std::string& name, const sol::optional<sol::table> options) {
            auto& world = detail::currentWorld(game);
            const auto chosen = engine::scripting::read_options<ScreenOptions>(options, "effects.screen");
            auto effect = luaEffect(game, world, name, chosen.duration.value_or(0.5f), chosen.uniforms);
            if (chosen.x && chosen.y) effect.worldCenter = sf::Vector2f(*chosen.x, *chosen.y);
            if (chosen.follow) effect.follow = *chosen.follow;
            return drawing::addScreenShader(world, std::move(effect), chosen.stack);
        };

        effects["stop_screen"] = [&game](const int id) {
            return game.getRenderPipeline().removeScreenEffect(id);
        };

        // effects.flash(x, y [, {color, radius, intensity, flicker, duration, fade}])
        effects["flash"] = [&game](const float x, const float y, const sol::optional<sol::table> options) {
            const auto chosen = engine::scripting::read_options<FlashOptions>(options, "effects.flash");
            const engine::graphics::Light light{.color = chosen.color, .intensity = chosen.intensity, .radius = chosen.radius,
                                                .flicker = chosen.flicker, .fade = chosen.fade};
            return drawing::flashLight(detail::currentWorld(game), {x, y}, light, chosen.duration);
        };

        // effects.sprite(name, x, y [, {scale, glow}])
        effects["sprite"] = [&game](const std::string& name, const float x, const float y, const sol::optional<sol::table> options) {
            const auto chosen = engine::scripting::read_options<SpriteOptions>(options, "effects.sprite");
            drawing::spawnEffect(detail::currentWorld(game), name, {x, y}, chosen.scale, chosen.glow);
        };

        // effects.bolt(x, y, to_x, to_y [, {color, width, duration}]): lightning between the two
        effects["bolt"] = [&game](const float x, const float y, const float toX, const float toY, const sol::optional<sol::table> options) {
            const auto look = engine::scripting::read_options<drawing::BoltLook>(options, "effects.bolt");
            return drawing::spawnBolt(detail::currentWorld(game), {x, y}, {toX, toY}, look);
        };

        effects["sound"] = [&game](const std::string& name, sol::optional<float> volume) {
            drawing::playSound(detail::currentWorld(game), name, volume.value_or(1.f));
        };
    }
}
