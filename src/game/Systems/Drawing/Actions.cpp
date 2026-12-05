#include "Actions.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "Components/ActionEffects.h"
#include "Components/Drawable.h"
#include "Components/Health.h"
#include "Components/Pickup.h"
#include "Components/Player.h"
#include "Components/ShaderEffects.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Game.h"
#include "Graphics/RenderPipeline.h"
#include "Scripting/LuaCall.h"
#include "Scripting/LuaScripts.h"
#include "Systems/Drawing/Effects.h"
#include "Systems/Queries.h"
#include "Utility/Log.h"

namespace ms::systems {
    namespace {
        // timed shaders an entity keeps at once; the oldest makes room
        constexpr std::size_t MaxEntityEffects = 8;

        graphics::UniformValue resolve(utility::AssetManager& assets, const content::UniformSpec& uniform) {
            return std::visit([&](const auto& value) -> graphics::UniformValue {
                using V = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<V, std::string>) {
                    const auto* texture = assets.findTexture(value);
                    if (!texture) {
                        logging::writeOnce<logging::Level::Warn>("uniform texture " + value,
                                                                 "No texture '{}' for uniform '{}'", value,
                                                                 uniform.name);
                    }
                    return texture;
                } else {
                    return value;
                }
            }, uniform.value);
        }

        // the list for `action`: the subject's own table first, then the defaults
        // ("player_<action>" before "<action>" for the player's ship)
        const std::vector<content::EffectSpec>* findEffects(
            World& world, const std::string_view action, const ecs::Entity subject,
            const std::shared_ptr<const content::ActionTable>& first,
            std::shared_ptr<const content::ActionTable>& keepAlive) {
            auto& ecs = world.getECS();
            // a table handed in with the action (a turret's own "effects") comes first
            if (first) {
                if (const auto found = first->find(action); found != first->end()) {
                    keepAlive = first;
                    return &found->second;
                }
            }
            if (const auto* own = ecs.tryGetComponent<components::ActionEffects>(subject); own && own->table) {
                if (const auto found = own->table->find(action); found != own->table->end()) {
                    keepAlive = own->table;
                    return &found->second;
                }
            }
            keepAlive = world.getGame().getActions();
            if (!keepAlive) return nullptr;
            if (ecs.hasComponent<components::Player>(subject)) {
                if (const auto found = keepAlive->find("player_" + std::string(action)); found != keepAlive->end()) {
                    return &found->second;
                }
            }
            const auto found = keepAlive->find(action);
            return found == keepAlive->end() ? nullptr : &found->second;
        }

        // the details as Lua sees them: only the fields that are set
        sol::table detailsTable(sol::state& lua, const ActionDetails& details) {
            sol::table table = lua.create_table();
            if (details.scale != 1.f) table["scale"] = details.scale;
            if (details.amount) {
                table["amount"] = *details.amount;
                table["critical"] = details.critical;
            }
            if (details.damageType) table["damage_type"] = *details.damageType;
            if (details.source != ecs::NullEntity) table["source"] = details.source;
            if (details.projectile != ecs::NullEntity) table["projectile"] = details.projectile;
            if (details.target != ecs::NullEntity) table["target"] = details.target;
            if (details.radius) table["radius"] = *details.radius;
            return table;
        }

        void runEffect(World& world, const content::EffectSpec& spec, const ecs::Entity subject,
                       const std::optional<sf::Vector2f> position, const std::string_view action,
                       const ActionDetails& details, const sol::table& luaDetails) {
            const float scale = details.scale;
            using Kind = content::EffectSpec::Kind;
            switch (spec.kind) {
                case Kind::Shader:
                    addEntityShader(world, subject, makeShaderEffect(world, spec.name, spec.duration, spec.uniforms));
                    break;
                case Kind::Material:
                    setEntityMaterial(world, subject, makeShaderEffect(world, spec.name, 0.f, spec.uniforms));
                    break;
                case Kind::Screen: {
                    auto effect = makeShaderEffect(world, spec.name, spec.duration, spec.uniforms);
                    effect.worldCenter = position;
                    if (spec.follow) effect.follow = subject;
                    addScreenShader(world, std::move(effect), spec.stack);
                    break;
                }
                case Kind::Light:
                    if (position) flashLight(world, *position, spec.light, spec.duration);
                    break;
                case Kind::Sprite:
                    if (position) spawnEffect(world, spec.name, *position, spec.scale * scale, spec.glow);
                    break;
                case Kind::Sound:
                    playSound(world, spec.name, spec.volume);
                    break;
                case Kind::Tint:
                    tintEntity(world, subject, spec.color, spec.duration, spec.glow);
                    break;
                case Kind::Blink: {
                    float duration = spec.duration;
                    // no "duration": blink while the subject can't be hurt, or for a pickup
                    // until it vanishes
                    if (!spec.durationSet) {
                        auto& ecs = world.getECS();
                        if (const auto* health = ecs.tryGetComponent<components::Health>(subject)) {
                            duration = health->invulnerableFor;
                        } else if (const auto* pickup = ecs.tryGetComponent<components::Pickup>(subject)) {
                            duration = pickup->lifeLeft;
                        } else {
                            duration = 0.f;
                        }
                    }
                    if (duration > 0.f) blinkEntity(world, subject, spec.alpha, duration, spec.rate);
                    break;
                }
                case Kind::Lua: {
                    // found in its script (or the globals) when the table loaded; follows F5
                    const auto* function = spec.function.get();
                    if (!function) break;
                    if (!function->defined()) {
                        // switched off after an error (already logged), or never defined
                        if (!function->isDisabled()) {
                            logging::writeOnce<logging::Level::Warn>(
                                "action lua " + spec.script + ":" + spec.name,
                                "Action '{}' calls Lua '{}' {}, which isn't defined", action, spec.name,
                                spec.script.empty() ? std::string("(a shared global)") : "in " + spec.script);
                        }
                        break;
                    }
                    const sf::Vector2f at = position.value_or(sf::Vector2f{});
                    // a failing function is switched off until F5, like spell hooks
                    (void)function->call("action effect lua '" + spec.name + "'", subject, at.x, at.y,
                                         std::string(action), luaDetails);
                    break;
                }
            }
        }
    }

    void triggerAction(World& world, const std::string_view action, const ecs::Entity subject,
                       std::optional<sf::Vector2f> position, const ActionDetails& details) {
        std::shared_ptr<const content::ActionTable> keepAlive; // the list stays valid while effects run
        const auto* effects = findEffects(world, action, subject, details.effects, keepAlive);
        // Lua listeners from effects.on(action, fn), copied first: they may add or remove some
        std::vector<sol::protected_function> listeners;
        auto& lua = world.getGame().getScripts().state();
        if (const sol::optional<sol::table> registered = lua["effects"]["_listeners"][std::string(action)]) {
            for (const auto& entry : *registered) {
                if (entry.second.get_type() == sol::type::function) listeners.push_back(entry.second.as<sol::protected_function>());
            }
        }
        if ((!effects || effects->empty()) && listeners.empty()) return;
        if (!position) position = positionOf(world.getECS(), subject);
        // made only when some Lua will see it
        const bool luaEffects = effects && std::ranges::any_of(*effects, [](const content::EffectSpec& spec) {
            return spec.kind == content::EffectSpec::Kind::Lua;
        });
        const sol::table luaDetails = luaEffects || !listeners.empty() ? detailsTable(lua, details) : sol::table{};
        if (effects) {
            for (const auto& spec : *effects) runEffect(world, spec, subject, position, action, details, luaDetails);
        }
        const sf::Vector2f at = position.value_or(sf::Vector2f{});
        for (const auto& listener : listeners) {
            scripting::callChecked(listener, "effects.on('" + std::string(action) + "')", subject, at.x, at.y,
                                   std::string(action), luaDetails);
        }
    }

    void runFrameHooks(Game& game, const float deltaTime) {
        auto& lua = game.getScripts().state();
        const sol::optional<sol::table> hooks = lua["effects"]["_frame"];
        if (!hooks) return;
        std::vector<sol::protected_function> functions;
        for (const auto& entry : *hooks) {
            if (entry.second.get_type() == sol::type::function) functions.push_back(entry.second.as<sol::protected_function>());
        }
        for (const auto& function : functions) scripting::callChecked(function, "effects.every_frame", deltaTime);
    }

    graphics::ShaderEffect makeShaderEffect(World& world, const std::string_view shaderName, const float duration,
                                            const std::vector<content::UniformSpec>& uniforms) {
        return makeShaderEffect(world.getGame().getAssetManager(), shaderName, duration, uniforms);
    }

    graphics::ShaderEffect makeShaderEffect(utility::AssetManager& assets, const std::string_view shaderName,
                                            const float duration, const std::vector<content::UniformSpec>& uniforms) {
        graphics::ShaderEffect effect;
        effect.name = std::string(shaderName);
        effect.duration = duration;
        effect.shader = assets.findShader(shaderName);
        effect.uses = assets.uniformsOf(effect.shader);
        if (!effect.shader) {
            logging::writeOnce<logging::Level::Warn>("shader " + effect.name,
                                                     "No shader '{}' (or it failed to compile); the effect is skipped",
                                                     shaderName);
        }
        for (const auto& uniform : uniforms) effect.setUniform(uniform.name, resolve(assets, uniform));
        return effect;
    }

    bool addEntityShader(World& world, const ecs::Entity entity, graphics::ShaderEffect effect) {
        auto& ecs = world.getECS();
        if (!effect.shader || !ecs.hasComponent<components::Drawable>(entity)) return false;
        auto* effects = ecs.tryGetComponent<components::ShaderEffects>(entity);
        if (!effects) effects = &ecs.addComponent<components::ShaderEffects>(entity);
        if (effects->timed.size() >= MaxEntityEffects) effects->timed.erase(effects->timed.begin());
        effect.elapsed = 0.f;
        effects->timed.push_back(std::move(effect));
        return true;
    }

    bool setEntityMaterial(World& world, const ecs::Entity entity, graphics::ShaderEffect effect) {
        auto& ecs = world.getECS();
        if (!effect.shader || !ecs.hasComponent<components::Drawable>(entity)) return false;
        auto* effects = ecs.tryGetComponent<components::ShaderEffects>(entity);
        if (!effects) effects = &ecs.addComponent<components::ShaderEffects>(entity);
        effect.duration = 0.f;
        effects->material = std::move(effect);
        return true;
    }

    void clearEntityShaders(World& world, const ecs::Entity entity) {
        auto& ecs = world.getECS();
        if (ecs.hasComponent<components::ShaderEffects>(entity)) ecs.removeComponent<components::ShaderEffects>(entity);
    }

    int addScreenShader(World& world, graphics::ShaderEffect effect, const bool stack) {
        auto& pipeline = world.getRenderPipeline();
        if (!effect.shader || !pipeline.settings.screenEffects) return 0;
        if (!stack) {
            if (auto* running = pipeline.findScreenEffect(effect.name)) {
                const int id = running->id;
                *running = std::move(effect);
                running->id = id;
                running->elapsed = 0.f;
                return id;
            }
        }
        return pipeline.addScreenEffect(std::move(effect));
    }

    ecs::Entity flashLight(World& world, const sf::Vector2f position, components::Light light, const float duration) {
        if (light.radius <= 0.f || light.intensity <= 0.f || duration <= 0.f) return ecs::NullEntity;
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        ecs.addComponent<components::Transform>(entity).setPosition(position);
        light.duration = duration;
        light.age = 0.f;
        light.removeEntity = true;
        ecs.addComponent<components::Light>(entity, light);
        return entity;
    }
}
