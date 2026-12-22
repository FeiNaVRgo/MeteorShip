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
#include "engine/Scripting/lua_event_bindings.h"
#include "engine/Scripting/LuaBind.h"
#include "game/Combat/Queries.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Traits.h"
#include "game/Ship/TraitState.h"
#include "game/Pilots/PilotRegistry.h"

namespace ms::pilots {
    void lua_pilot_bind(sol::state& lua) {
        using engine::scripting::bind_view;
        installPilotRegistry(lua);
        // context.trait in every hook and ability of a pilot's or an item's: its id, its
        // strength, and the table its script keeps things in
        bind_view<ship::GivenTrait>(lua, "Trait")
            .property("state", [](const ship::GivenTrait& given, sol::this_state state) { return given.state->in(state); });
        // what an ability's use and on_end get: world, entity, name, trait, and in use the
        // cooldown and duration it may change
        bind_view<ship::AbilityContext>(lua, "AbilityContext")
            .property("ecs", [](const ship::AbilityContext& context) -> engine::ecs::ECS& { return context.world.getECS(); })
            .property("position", [](const ship::AbilityContext& context) {
                return combat::positionOf(context.world.getECS(), context.entity).value_or(sf::Vector2f{});
            })
            .method("forward", [](const ship::AbilityContext& context) {
                return combat::forwardOf(context.world.getECS(), context.entity);
            });
        // what a pilot's or an item's hooks get: world, ship, trait, victim (on_kill; nil
        // otherwise), wave (on_wave_started; 0 otherwise), delta_time (on_update), and event, the table of a game
        // event's fields (its on_<name>; nil otherwise). context:grow(growth) has its stats give
        // that much more from now on; context:strength_of(id) is another trait's strength, 0 when
        // the ship hasn't got it ("relic:ash_lung", "shape:fire_square")
        bind_view<ship::TraitContext>(lua, "TraitContext")
            .property("ecs", [](const ship::TraitContext& context) -> engine::ecs::ECS& { return context.world.getECS(); })
            .property("event", [](const ship::TraitContext& context, sol::this_state state) -> sol::object {
                if (!context.eventType || !context.event) return sol::make_object(state, sol::lua_nil);
                engine::scripting::push_event_table(state, *context.eventType, context.event);
                return sol::stack::pop<sol::object>(state);
            })
            .method("grow", [](const ship::TraitContext& context, const float growth) {
                if (context.trait) ship::growTrait(context.world.getECS(), context.ship, context.trait->id, growth);
            })
            .method("strength_of", [](const ship::TraitContext& context, const std::string& id) {
                const auto* traits = context.world.getECS().tryGetComponent<ship::Traits>(context.ship);
                const auto* given = traits ? traits->find(id) : nullptr;
                return given ? given->strength : 0.f;
            });
    }
}
