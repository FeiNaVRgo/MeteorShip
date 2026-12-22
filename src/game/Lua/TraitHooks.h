#ifndef METEORSHIP_TRAITHOOKS_H
#define METEORSHIP_TRAITHOOKS_H

// Where a trait's Lua functions go (Ship/Traits.h), by the name they have in a pilot's table or
// an item's file: on_kill, on_damage, on_<any game event>, and an ability's use and on_end. The
// functions are either kind luaHook takes (engine/Scripting/LuaHook.h).

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/World.h"
#include "engine/Events/Event.h"
#include "engine/Scripting/LuaBind.h"
#include "engine/Scripting/LuaHook.h"
#include "game/Combat/Damage.h"
#include "game/Lua/Hooks.h"
#include "game/Ship/Traits.h"

namespace ms::lua {
    // DamageContext, what an "on_damage" hook gets (enemies, the ship, ecs:set_on_damage) and an
    // "on_deal_damage" one: return a number to have that much instead; less than `health` survives
    // the hit. `trait`: whose hook it is, when a pilot's or an item's (nil otherwise), and
    // context:strength_of(id) how strong another of that ship's is, as a TraitContext's.
    inline void bindDamageContext(sol::state& lua) {
        engine::scripting::bind_view<combat::DamageContext>(lua, "DamageContext")
            .method("strength_of", [](const combat::DamageContext& context, const std::string& id) {
                if (!context.trait) return 0.f;
                auto& ecs = context.world.getECS();
                // the ship takes it, or else deals it
                const auto* traits = ecs.tryGetComponent<ship::Traits>(context.entity);
                const bool takes = traits && std::ranges::contains(traits->all(), context.trait, &std::shared_ptr<ship::GivenTrait>::get);
                return ship::strengthOf(ecs, takes ? context.entity : context.source, id);
            });
    }

    inline constexpr std::string_view OnDamage = "on_damage";
    inline constexpr std::string_view OnDealDamage = "on_deal_damage";

    // the game event an "on_<name>" hook hears; nullptr when it names none
    [[nodiscard]] inline const engine::EventType* eventOfHook(const std::string_view key) {
        constexpr std::string_view prefix = "on_";
        return key.starts_with(prefix) ? engine::EventRegistry::instance().find(key.substr(prefix.size())) : nullptr;
    }

    // every hook a trait can have, by name, in alphabetical order
    [[nodiscard]] inline std::vector<std::string> traitHookNames() {
        std::vector<std::string> names{std::string(OnDamage), std::string(OnDealDamage)};
        for (const auto& [name, slot] : ship::Trait::slots) names.emplace_back(name);
        for (const auto* type : engine::EventRegistry::instance().types()) {
            if (!type->luaName.empty()) names.push_back("on_" + type->luaName);
        }
        std::ranges::sort(names);
        names.erase(std::ranges::unique(names).begin(), names.end()); // on_wave_started is both
        return names;
    }

    // Puts the function where hooks of that name go; false, changing nothing, when there is no
    // such hook. `what` names it when it fails ("pilot 'vex' on_kill").
    template<typename Function>
    bool setTraitHook(ship::Trait& trait, const std::string_view key, Function function, std::string what) {
        using engine::scripting::luaHook;
        if (key == OnDamage) {
            trait.onDamage = damageHook(std::move(function), std::move(what));
            return true;
        }
        if (key == OnDealDamage) {
            trait.onDealDamage = damageHook(std::move(function), std::move(what));
            return true;
        }
        for (const auto& [name, slot] : ship::Trait::slots) {
            if (name != key) continue;
            trait.*slot = luaHook(std::move(function), std::move(what));
            return true;
        }
        const auto* event = eventOfHook(key);
        if (event) trait.onEvent.emplace_back(event, luaHook(std::move(function), std::move(what)));
        return event != nullptr;
    }

    // false, and only false, says it wasn't used after all
    template<typename Function>
    [[nodiscard]] ship::AbilityUse abilityUse(Function function, std::string what) {
        return engine::scripting::luaHook(std::move(function), std::move(what), &engine::scripting::LuaAnswer::accepted);
    }

    template<typename Function>
    [[nodiscard]] ship::AbilityEnd abilityEnd(Function function, std::string what) {
        return engine::scripting::luaHook(std::move(function), std::move(what));
    }
}

#endif //METEORSHIP_TRAITHOOKS_H
