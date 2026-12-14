// lua_pilot_bind: see lua_pilot_bindings.h
#include "game/Pilots/lua_pilot_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Core/Math.h"
#include "game/Ship/Abilities.h"
#include "game/Pilots/PilotRegistry.h"

namespace ms::pilots {
    namespace {
        std::optional<engine::ecs::Entity> entityOrNil(const engine::ecs::Entity entity) {
            return entity == engine::ecs::NullEntity ? std::nullopt : std::optional(entity);
        }

        // the way the ship's nose points, length 1 (0, 0 without a Transform)
        sf::Vector2f forwardOf(engine::World& world, const engine::ecs::Entity ship) {
            const auto* transform = world.getECS().tryGetComponent<engine::ecs::Transform>(ship);
            return transform ? engine::core::angleToVector(transform->getRotation()) : sf::Vector2f{};
        }

        sf::Vector2f positionOf(engine::World& world, const engine::ecs::Entity ship) {
            const auto* transform = world.getECS().tryGetComponent<engine::ecs::Transform>(ship);
            return transform ? transform->getPosition() : sf::Vector2f{};
        }
    }

    void lua_pilot_bind(sol::state& lua) {
        installPilotRegistry(lua);

        lua.new_usertype<ship::AbilityContext>("AbilityContext", sol::no_constructor,
            "world", sol::readonly_property([](ship::AbilityContext& context) -> engine::World& { return context.world; }),
            "ecs", sol::readonly_property([](ship::AbilityContext& context) -> engine::ecs::ECS& { return context.world.getECS(); }),
            "entity", sol::readonly_property([](const ship::AbilityContext& context) { return context.entity; }),
            "name", sol::readonly_property([](const ship::AbilityContext& context) { return context.name; }),
            // use: what it waits after this use, and how long until its on_end
            "cooldown", &ship::AbilityContext::cooldown,
            "duration", &ship::AbilityContext::duration,
            "position", sol::readonly_property([](ship::AbilityContext& context) { return positionOf(context.world, context.entity); }),
            "forward", [](ship::AbilityContext& context) { return forwardOf(context.world, context.entity); });

        lua.new_usertype<ship::PilotContext>("PilotContext", sol::no_constructor,
            "world", sol::readonly_property([](ship::PilotContext& context) -> engine::World& { return context.world; }),
            "ecs", sol::readonly_property([](ship::PilotContext& context) -> engine::ecs::ECS& { return context.world.getECS(); }),
            "ship", sol::readonly_property([](const ship::PilotContext& context) { return context.ship; }),
            // on_kill: what was killed (nil otherwise)
            "victim", sol::readonly_property([](const ship::PilotContext& context) { return entityOrNil(context.victim); }),
            // on_wave_started: the wave (0 otherwise)
            "wave", sol::readonly_property([](const ship::PilotContext& context) { return context.wave; }));
    }
}
