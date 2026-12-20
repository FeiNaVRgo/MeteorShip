// lua_pilot_bind: see lua_pilot_bindings.h
#include "game/Pilots/lua_pilot_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/World.h"
#include "engine/Scripting/LuaBind.h"
#include "game/Combat/Queries.h"
#include "game/Ship/Abilities.h"
#include "game/Pilots/PilotRegistry.h"

namespace ms::pilots {
    void lua_pilot_bind(sol::state& lua) {
        using engine::scripting::bind_view;
        installPilotRegistry(lua);
        // what an ability's use and on_end get: world, entity, name, and in use the
        // cooldown and duration it may change
        bind_view<ship::AbilityContext>(lua, "AbilityContext")
            .property("ecs", [](const ship::AbilityContext& context) -> engine::ecs::ECS& { return context.world.getECS(); })
            .property("position", [](const ship::AbilityContext& context) {
                return combat::positionOf(context.world.getECS(), context.entity).value_or(sf::Vector2f{});
            })
            .method("forward", [](const ship::AbilityContext& context) {
                return combat::forwardOf(context.world.getECS(), context.entity);
            });
        // what a pilot's passive hooks get: world, ship, victim (on_kill; nil otherwise),
        // wave (on_wave_started; 0 otherwise)
        bind_view<ship::PilotContext>(lua, "PilotContext")
            .property("ecs", [](const ship::PilotContext& context) -> engine::ecs::ECS& { return context.world.getECS(); });
    }
}
