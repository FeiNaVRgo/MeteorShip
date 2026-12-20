#include "game/Drawing/Actions.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <typeinfo>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>

#include "game/Drawing/ActionEffects.h"
#include "engine/Graphics/Drawable.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Player.h"
#include "engine/Graphics/ShaderEffects.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "engine/Graphics/RenderPipeline.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaScripts.h"
#include "game/Drawing/Effects.h"
#include "game/Combat/Queries.h"
#include "engine/Core/Log.h"
#include "engine/Core/Name.h"
#include "engine/Events/Event.h"
#include "engine/Scripting/lua_event_bindings.h"

namespace ms::drawing {
    namespace {
        // timed shaders an entity keeps at once; the oldest makes room
        constexpr std::size_t MaxEntityEffects = 8;

        engine::graphics::UniformValue resolve(engine::assets::AssetManager& assets, const content::UniformSpec& uniform) {
            return std::visit([&](const auto& value) -> engine::graphics::UniformValue {
                using V = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<V, std::string>) {
                    const auto* texture = assets.findTexture(value);
                    if (!texture) {
                        engine::log::writeOnce<engine::log::Level::Warn>("uniform texture " + value,
                                                                 "No texture '{}' for uniform '{}'", value,
                                                                 uniform.name);
                    }
                    return texture;
                } else {
                    return value;
                }
            }, uniform.value);
        }

        // the list `action`: a table the event carries first (a turret's own "effects"),
        // then the subject's own, then the defaults ("player_<action>" before "<action>"
        // for the player's ship)
        const std::vector<content::EffectSpec>* findEffects(
            engine::World& world, const std::string_view action, const engine::ecs::Entity subject,
            const content::ActionTable* first, std::shared_ptr<const content::ActionTable>& keepAlive) {
            auto& ecs = world.getECS();
            if (first) {
                if (const auto found = first->find(action); found != first->end()) return &found->second;
            }
            if (const auto* own = ecs.tryGetComponent<ActionEffects>(subject); own && own->table) {
                if (const auto found = own->table->find(action); found != own->table->end()) {
                    keepAlive = own->table;
                    return &found->second;
                }
            }
            keepAlive = world.service<content::SharedActionTable>();
            if (!keepAlive) return nullptr;
            if (ecs.hasComponent<ship::Player>(subject)) {
                if (const auto found = keepAlive->find("player_" + std::string(action)); found != keepAlive->end()) {
                    return &found->second;
                }
            }
            const auto found = keepAlive->find(action);
            return found == keepAlive->end() ? nullptr : &found->second;
        }

        void runEffect(engine::World& world, const content::EffectSpec& spec, const engine::ecs::Entity subject,
                       const std::optional<sf::Vector2f> position, const std::string_view action, const float scale,
                       const sol::table& luaEvent) {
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
                        if (const auto* health = ecs.tryGetComponent<combat::Health>(subject)) {
                            duration = health->invulnerableFor;
                        } else if (const auto* pickup = ecs.tryGetComponent<inventory::Pickup>(subject)) {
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
                            engine::log::writeOnce<engine::log::Level::Warn>(
                                "action lua " + spec.script + ":" + spec.name,
                                "Action '{}' calls Lua '{}' {}, which isn't defined", action, spec.name,
                                spec.script.empty() ? std::string("(a shared global)") : "in " + spec.script);
                        }
                        break;
                    }
                    const sf::Vector2f at = position.value_or(sf::Vector2f{});
                    // a failing function is switched off until F5, like spell hooks
                    (void)function->call("action effect lua '" + spec.name + "'", subject, at.x, at.y,
                                         std::string(action), luaEvent);
                    break;
                }
            }
        }
    }

    namespace {
        // Where an event type keeps what its effects need, found once per type from its
        // fields' names (see Actions.h). Offsets into the event's bytes.
        struct EffectFields {
            std::optional<std::size_t> subject;  // entity: engine::ecs::Entity
            std::optional<std::size_t> position; // position: sf::Vector2f
            std::optional<std::size_t> scale;    // scale: float
            std::optional<std::size_t> table;    // effects: const content::ActionTable*
            std::optional<std::size_t> action;   // action: engine::core::Name
            std::optional<std::size_t> placed;   // placed: bool
        };

        const EffectFields& effectFieldsOf(const engine::EventType& type) {
            static std::unordered_map<const engine::EventType*, EffectFields> known;
            if (const auto found = known.find(&type); found != known.end()) return found->second;
            EffectFields fields;
            for (const auto& field : type.fields) {
                const auto is = [&field](const std::string_view name, const std::type_info& kind) {
                    return field.name == name && *field.type == kind;
                };
                if (is("entity", typeid(engine::ecs::Entity))) fields.subject = field.offset;
                else if (is("position", typeid(sf::Vector2f))) fields.position = field.offset;
                else if (is("scale", typeid(float))) fields.scale = field.offset;
                else if (is("effects", typeid(const content::ActionTable*))) fields.table = field.offset;
                else if (is("action", typeid(engine::core::Name))) fields.action = field.offset;
                else if (is("placed", typeid(bool))) fields.placed = field.offset;
            }
            return known.emplace(&type, fields).first->second;
        }

        template<typename T>
        T fieldAt(const void* event, const std::size_t offset) {
            T value;
            std::memcpy(&value, static_cast<const unsigned char*>(event) + offset, sizeof(T));
            return value;
        }

        // plays the event's effect list, if it has one (see Actions.h)
        void playEffects(engine::World& world, const engine::EventType& type, const void* event) {
            const auto& fields = effectFieldsOf(type);
            const std::string_view action = fields.action ? fieldAt<engine::core::Name>(event, *fields.action).view()
                                                          : std::string_view(type.effects);
            if (action.empty()) return;
            const auto subject = fields.subject ? fieldAt<engine::ecs::Entity>(event, *fields.subject) : engine::ecs::NullEntity;
            std::shared_ptr<const content::ActionTable> keepAlive; // the list stays valid while effects run
            const auto* first = fields.table ? fieldAt<const content::ActionTable*>(event, *fields.table) : nullptr;
            const auto* effects = findEffects(world, action, subject, first, keepAlive);
            if (!effects || effects->empty()) return;

            std::optional<sf::Vector2f> position;
            if (fields.position && (!fields.placed || fieldAt<bool>(event, *fields.placed))) {
                position = fieldAt<sf::Vector2f>(event, *fields.position);
            } else {
                position = combat::positionOf(world.getECS(), subject);
            }
            const float scale = fields.scale ? fieldAt<float>(event, *fields.scale) : 1.f;
            // the event as a table, made only when a "lua" effect will see it
            sol::table luaEvent;
            if (std::ranges::any_of(*effects, [](const content::EffectSpec& spec) { return spec.kind == content::EffectSpec::Kind::Lua; })) {
                lua_State* L = world.service<engine::scripting::ScriptManager>().state().lua_state();
                engine::scripting::push_event_table(L, type, event);
                luaEvent = sol::stack::pop<sol::table>(L);
            }
            for (const auto& spec : *effects) runEffect(world, spec, subject, position, action, scale, luaEvent);
        }
    }

    void playEffectsOnEvents(engine::World& world) {
        // the connection lasts as long as the world's reactions bus
        (void)world.getReactions().subscribeAll(
            [&world](const engine::EventType& type, const void* event) { playEffects(world, type, event); });
    }

    void runFrameHooks(Game& game, const float deltaTime) {
        auto& lua = game.getScripts().state();
        const sol::optional<sol::table> hooks = lua["effects"]["_frame"];
        if (!hooks) return;
        std::vector<sol::protected_function> functions;
        for (const auto& entry : *hooks) {
            if (entry.second.get_type() == sol::type::function) functions.push_back(entry.second.as<sol::protected_function>());
        }
        for (const auto& function : functions) (void)engine::scripting::callLua(function, "effects.every_frame", deltaTime);
    }

    engine::graphics::ShaderEffect makeShaderEffect(engine::World& world, const std::string_view shaderName, const float duration,
                                            const std::vector<content::UniformSpec>& uniforms) {
        return makeShaderEffect(world.service<engine::assets::AssetManager>(), shaderName, duration, uniforms);
    }

    engine::graphics::ShaderEffect makeShaderEffect(engine::assets::AssetManager& assets, const std::string_view shaderName,
                                            const float duration, const std::vector<content::UniformSpec>& uniforms) {
        engine::graphics::ShaderEffect effect;
        effect.name = std::string(shaderName);
        effect.duration = duration;
        effect.shader = assets.findShader(shaderName);
        effect.uses = assets.uniformsOf(effect.shader);
        if (!effect.shader) {
            engine::log::writeOnce<engine::log::Level::Warn>("shader " + effect.name,
                                                     "No shader '{}' (or it failed to compile); the effect is skipped",
                                                     shaderName);
        }
        for (const auto& uniform : uniforms) effect.setUniform(uniform.name, resolve(assets, uniform));
        return effect;
    }

    bool addEntityShader(engine::World& world, const engine::ecs::Entity entity, engine::graphics::ShaderEffect effect) {
        auto& ecs = world.getECS();
        if (!effect.shader || !ecs.hasComponent<engine::graphics::Drawable>(entity)) return false;
        auto* effects = ecs.tryGetComponent<engine::graphics::ShaderEffects>(entity);
        if (!effects) effects = &ecs.addComponent<engine::graphics::ShaderEffects>(entity);
        if (effects->timed.size() >= MaxEntityEffects) effects->timed.erase(effects->timed.begin());
        effect.elapsed = 0.f;
        effects->timed.push_back(std::move(effect));
        return true;
    }

    bool setEntityMaterial(engine::World& world, const engine::ecs::Entity entity, engine::graphics::ShaderEffect effect) {
        auto& ecs = world.getECS();
        if (!effect.shader || !ecs.hasComponent<engine::graphics::Drawable>(entity)) return false;
        auto* effects = ecs.tryGetComponent<engine::graphics::ShaderEffects>(entity);
        if (!effects) effects = &ecs.addComponent<engine::graphics::ShaderEffects>(entity);
        effect.duration = 0.f;
        effects->material = std::move(effect);
        return true;
    }

    void clearEntityShaders(engine::World& world, const engine::ecs::Entity entity) {
        auto& ecs = world.getECS();
        if (ecs.hasComponent<engine::graphics::ShaderEffects>(entity)) ecs.removeComponent<engine::graphics::ShaderEffects>(entity);
    }

    int addScreenShader(engine::World& world, engine::graphics::ShaderEffect effect, const bool stack) {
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

    engine::ecs::Entity flashLight(engine::World& world, const sf::Vector2f position, engine::graphics::Light light, const float duration) {
        if (light.radius <= 0.f || light.intensity <= 0.f || duration <= 0.f) return engine::ecs::NullEntity;
        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        ecs.addComponent<engine::ecs::Transform>(entity).setPosition(position);
        light.duration = duration;
        light.age = 0.f;
        light.removeEntity = true;
        ecs.addComponent<engine::graphics::Light>(entity, light);
        return entity;
    }
}
