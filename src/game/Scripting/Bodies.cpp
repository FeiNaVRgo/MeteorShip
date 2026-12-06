#include "game/Scripting/Bodies.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <memory>

#include "engine/Components/Body.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaJson.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Random.h"
#include "game/Components/ActionEffects.h"
#include "game/Content/ActionTable.h"
#include "game/Systems/Drawing/Actions.h"

namespace ms::scripting {
    namespace {
        // a kind's effects once read, kept in its table as `_effects` (bodies.define clears it)
        struct ParsedEffects {
            std::shared_ptr<const content::ActionTable> table;
        };

        // the kind's `effects` table read like a definition's "effects"; nullptr for none
        std::shared_ptr<const content::ActionTable> effectsOf(engine::scripting::ScriptManager& scripts, sol::table kind,
                                                              const std::string& id) {
            if (const sol::object parsed = kind["_effects"]; parsed.is<ParsedEffects>()) {
                return parsed.as<ParsedEffects&>().table;
            }
            const sol::object effects = kind["effects"];
            if (effects.get_type() != sol::type::table) return nullptr;
            const std::string where = "body '" + id + "' effects";
            std::shared_ptr<const content::ActionTable> table;
            try {
                const auto value = engine::scripting::toJson(effects, where);
                // an empty table reads as an empty list: no effects of its own
                if (value.is_object()) {
                    const engine::utility::json::Reader reader(value.as_object(), where);
                    table = content::parseActionTable(reader, {.manager = &scripts});
                }
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>(where, "{}: {}", where, error.what());
            }
            kind["_effects"] = ParsedEffects{table};
            return table;
        }
    }

    sol::optional<sol::table> bodyKind(sol::state_view lua, const std::string_view id) {
        const sol::optional<sol::table> kinds = lua["bodies"]["kinds"];
        if (!kinds) return sol::nullopt;
        const sol::object kind = (*kinds)[std::string(id)];
        if (kind.get_type() != sol::type::table) return sol::nullopt;
        return kind.as<sol::table>();
    }

    engine::ecs::Entity spawnBody(engine::World& world, engine::scripting::ScriptManager& scripts, const std::string& kindId,
                                  const sf::Vector2f position, engine::components::Placement placement) {
        const auto kind = bodyKind(scripts.state(), kindId);
        if (!kind) {
            engine::logging::writeOnce<engine::logging::Level::Warn>(
                "unknown body " + kindId, "No body kind '{}' (a script defines one with bodies.define)", kindId);
            return engine::ecs::NullEntity;
        }
        const sol::object make = (*kind)["make"];
        if (make.get_type() != sol::type::function) return engine::ecs::NullEntity;
        auto& random = engine::utility::random();
        if (placement.seed == 0) placement.seed = random.integer<std::uint64_t>(1, std::numeric_limits<std::uint64_t>::max());
        const float scale = std::max(placement.scale, 0.01f);

        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::components::Transform>(entity);
        transform.setPosition(position);
        transform.setRotation(sf::degrees(placement.rotation));
        ecs.addComponent<engine::components::Rigidbody>(
            entity, engine::components::Rigidbody{.velocity = placement.velocity, .spin = placement.spin});
        ecs.addComponent<engine::components::Body>(
            entity, engine::components::Body{.kind = kindId, .scale = scale, .seed = placement.seed,
                                             .keepWhole = kind->get_or("keep_whole", false)});
        if (auto effects = effectsOf(scripts, *kind, kindId)) {
            ecs.addComponent<components::ActionEffects>(entity, components::ActionEffects{std::move(effects)});
        }

        BodyContext context{.world = &world, .entity = entity, .kind = kindId, .scale = scale, .seed = placement.seed};
        bool made = false;
        {
            // math.random in make draws from the body's own stream: same seed, same body
            const engine::utility::ScopedRandomStream stream(random, placement.seed);
            made = engine::scripting::callChecked(make.as<sol::protected_function>(), "body '" + kindId + "' make", context);
        }
        if (!made) {
            if (ecs.isEntityAlive(entity)) ecs.destroyEntity(entity);
            return engine::ecs::NullEntity;
        }
        if (!ecs.isEntityAlive(entity)) return engine::ecs::NullEntity;
        systems::triggerAction(world, "spawn", entity, position);
        return entity;
    }

    void bodyDied(engine::World& world, engine::scripting::ScriptManager& scripts, const engine::ecs::Entity entity,
                  const engine::ecs::Entity killer) {
        const auto* body = world.getECS().tryGetComponent<engine::components::Body>(entity);
        if (!body) return;
        BodyContext context{.world = &world, .entity = entity, .kind = body->kind, .scale = body->scale,
                            .seed = body->seed, .killer = killer};
        const auto kind = bodyKind(scripts.state(), context.kind);
        if (!kind) return;
        const sol::object onDeath = (*kind)["on_death"];
        if (onDeath.get_type() != sol::type::function) return;
        (void)engine::scripting::callChecked(onDeath.as<sol::protected_function>(),
                                             "body '" + context.kind + "' on_death", context);
    }
}
