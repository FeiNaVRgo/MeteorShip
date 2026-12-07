// lua_pilot_bind and lua_pilot_access_bind: see lua_pilot_bindings.h
#include "game/LuaBindings/lua_pilot_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "engine/LuaBindings/lua_component_refs.h"
#include "engine/LuaBindings/lua_reflection.h"
#include "engine/Utility/Math.h"
#include "game/Components/Abilities.h"
#include "game/Components/PilotStats.h"
#include "game/Scripting/PilotRegistry.h"

namespace ms::scripting {
    namespace {
        std::optional<engine::ecs::Entity> entityOrNil(const engine::ecs::Entity entity) {
            return entity == engine::ecs::NullEntity ? std::nullopt : std::optional(entity);
        }

        // the way the ship's nose points, length 1 (0, 0 without a Transform)
        sf::Vector2f forwardOf(engine::World& world, const engine::ecs::Entity ship) {
            const auto* transform = world.getECS().tryGetComponent<engine::components::Transform>(ship);
            return transform ? engine::utility::angleToVector(transform->getRotation()) : sf::Vector2f{};
        }

        sf::Vector2f positionOf(engine::World& world, const engine::ecs::Entity ship) {
            const auto* transform = world.getECS().tryGetComponent<engine::components::Transform>(ship);
            return transform ? transform->getPosition() : sf::Vector2f{};
        }

        components::Ability& named(components::Abilities& abilities, const std::string& name) {
            auto* ability = abilities.find(name);
            if (!ability) throw std::runtime_error("the ship has no ability '" + name + "'");
            return *ability;
        }
    }

    void lua_pilot_bind(sol::state& lua) {
        using namespace components;
        installPilotRegistry(lua);

        // damage, fire_rate, mana_recharge, scrap_gain
        engine::scripting::new_reflected_usertype_snake_case<PilotStats>(lua, "PilotStats", sol::constructors<sol::types<>>());

        // Found by name, and never handed out by reference: abilities:remaining("Blink")
        lua.new_usertype<Abilities>("Abilities", sol::no_constructor,
            "names", [](const Abilities& abilities) {
                std::vector<std::string> names;
                for (const auto& ability : abilities.list) names.push_back(ability.name);
                return sol::as_table(names);
            },
            "has", [](const Abilities& abilities, const std::string& name) { return abilities.find(name) != nullptr; },
            "is_ready", [](Abilities& abilities, const std::string& name) {
                const auto& ability = named(abilities, name);
                return ability.ready() && ability.active == 0.f;
            },
            // seconds until it can be used again
            "remaining", [](Abilities& abilities, const std::string& name) { return named(abilities, name).remaining; },
            "set_remaining", [](Abilities& abilities, const std::string& name, const float seconds) {
                named(abilities, name).remaining = std::max(0.f, seconds);
            },
            "cooldown", [](Abilities& abilities, const std::string& name) { return named(abilities, name).cooldown; },
            "set_cooldown", [](Abilities& abilities, const std::string& name, const float seconds) {
                named(abilities, name).cooldown = std::max(0.f, seconds);
            },
            // seconds until its on_end; 0 while it isn't running
            "active", [](Abilities& abilities, const std::string& name) { return named(abilities, name).active; });

        lua.new_usertype<AbilityContext>("AbilityContext", sol::no_constructor,
            "world", sol::readonly_property([](AbilityContext& context) -> engine::World& { return context.world; }),
            "ecs", sol::readonly_property([](AbilityContext& context) -> engine::ecs::ECS& { return context.world.getECS(); }),
            "entity", sol::readonly_property([](const AbilityContext& context) { return context.entity; }),
            "name", sol::readonly_property([](const AbilityContext& context) { return context.name; }),
            // use: what it waits after this use, and how long until its on_end
            "cooldown", &AbilityContext::cooldown,
            "duration", &AbilityContext::duration,
            "position", sol::readonly_property([](AbilityContext& context) { return positionOf(context.world, context.entity); }),
            "forward", [](AbilityContext& context) { return forwardOf(context.world, context.entity); });

        lua.new_usertype<PilotContext>("PilotContext", sol::no_constructor,
            "world", sol::readonly_property([](PilotContext& context) -> engine::World& { return context.world; }),
            "ecs", sol::readonly_property([](PilotContext& context) -> engine::ecs::ECS& { return context.world.getECS(); }),
            "ship", sol::readonly_property([](const PilotContext& context) { return context.ship; }),
            // on_kill: what was killed (nil otherwise)
            "victim", sol::readonly_property([](const PilotContext& context) { return entityOrNil(context.victim); }),
            // on_wave_started: the wave (0 otherwise)
            "wave", sol::readonly_property([](const PilotContext& context) { return context.wave; }));
    }

    void lua_pilot_access_bind(sol::state& lua, sol::usertype<engine::ecs::ECS>& ecsType) {
        engine::scripting::bind_component_access<components::PilotStats>(lua, ecsType, "pilot_stats");
        engine::scripting::bind_component_access<components::Abilities>(lua, ecsType, "abilities");
    }
}
