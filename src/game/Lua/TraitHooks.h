#ifndef METEORSHIP_TRAITHOOKS_H
#define METEORSHIP_TRAITHOOKS_H

// Where a trait's Lua functions go (Ship/Traits.h), by the name they have in a pilot's table or
// an item's file: on_kill, on_damage, on_<any game event>, and an ability's use and on_end. The
// functions are either kind luaHook takes (engine/Scripting/LuaHook.h).

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/Events/Event.h"
#include "engine/Scripting/LuaHook.h"
#include "game/Lua/Hooks.h"
#include "game/Ship/Traits.h"

namespace ms::lua {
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
