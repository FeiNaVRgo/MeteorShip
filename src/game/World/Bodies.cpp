#include "game/World/Bodies.h"

#include <algorithm>
#include <exception>
#include <limits>
#include <memory>

#include "engine/ECS/Body.h"
#include "engine/ECS/Recipe.h"
#include "game/World/Spawners.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Scripting/LuaJson.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Files/Json.h"
#include "engine/Core/Log.h"
#include "engine/Core/Random.h"
#include "game/Drawing/ActionEffects.h"
#include "game/Content/ActionTable.h"
#include "game/World/WorldEvents.h"
#include "game/Drawing/Actions.h"

namespace ms::world {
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
                    const engine::files::json::Reader reader(value.as_object(), where);
                    table = content::parseActionTable(reader, {.manager = &scripts});
                }
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(where, "{}: {}", where, error.what());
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

    engine::ecs::Entity makeBody(engine::World& world, engine::scripting::ScriptManager& scripts, const std::string& kindId,
                                 const sf::Vector2f position, engine::ecs::Placement placement) {
        const auto kind = bodyKind(scripts.state(), kindId);
        if (!kind) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "unknown body " + kindId, "No body kind '{}' (a script defines one with bodies.define)", kindId);
            return engine::ecs::NullEntity;
        }
        const sol::object make = (*kind)["make"];
        if (make.get_type() != sol::type::function) return engine::ecs::NullEntity;
        auto& random = engine::core::random();
        if (placement.seed == 0) placement.seed = random.integer<std::uint64_t>(1, std::numeric_limits<std::uint64_t>::max());
        const float scale = std::max(placement.scale, 0.01f);

        auto& ecs = world.getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::ecs::Transform>(entity);
        transform.setPosition(position);
        transform.setRotation(sf::degrees(placement.rotation));
        ecs.addComponent<engine::physics::Rigidbody>(
            entity, engine::physics::Rigidbody{.velocity = placement.velocity, .spin = placement.spin});
        const bool keepWhole = kind->get_or("keep_whole", false);
        ecs.addComponent<engine::ecs::Body>(
            entity, engine::ecs::Body{.kind = kindId, .scale = scale, .seed = placement.seed, .keepWhole = keepWhole});
        // made again from its kind, seed and scale; its saved components put back where it was
        ecs.addComponent<engine::ecs::Recipe>(
            entity, engine::ecs::Recipe{.kind = std::string(recipe_kind::Body), .id = kindId, .seed = placement.seed,
                                        .scale = scale, .keepWhole = keepWhole});
        if (auto effects = effectsOf(scripts, *kind, kindId)) {
            ecs.addComponent<drawing::ActionEffects>(entity, drawing::ActionEffects{std::move(effects)});
        }

        BodyContext context{.world = &world, .entity = entity, .kind = kindId, .scale = scale, .seed = placement.seed};
        bool made = false;
        {
            // math.random in make draws from the body's own stream: same seed, same body
            const engine::core::ScopedRandomStream stream(random, placement.seed);
            made = engine::scripting::callChecked(make.as<sol::protected_function>(), "body '" + kindId + "' make", context);
        }
        if (!made) {
            if (ecs.isEntityAlive(entity)) ecs.destroyEntity(entity);
            return engine::ecs::NullEntity;
        }
        if (!ecs.isEntityAlive(entity)) return engine::ecs::NullEntity;
        world.raise(BodySpawned{.entity = entity, .position = position});
        return entity;
    }

    engine::spatial::EntityMaker bodyMaker(engine::World& world, engine::scripting::ScriptManager& scripts) {
        return {.make = [&world, &scripts](const engine::spatial::EntityRecipe& recipe) {
            return makeBody(world, scripts, recipe.id, recipe.position,
                            {.scale = recipe.scale, .rotation = recipe.rotation, .velocity = recipe.velocity,
                             .spin = recipe.spin, .seed = recipe.seed});
        }};
    }

    void bodyDied(engine::World& world, engine::scripting::ScriptManager& scripts, const engine::ecs::Entity entity,
                  const engine::ecs::Entity killer) {
        const auto* body = world.getECS().tryGetComponent<engine::ecs::Body>(entity);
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
