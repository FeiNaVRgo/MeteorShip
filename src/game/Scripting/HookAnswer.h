#ifndef METEORSHIP_HOOK_ANSWER_H
#define METEORSHIP_HOOK_ANSWER_H

// What a Lua hook can answer, read in one place so every hook wrapper agrees:
//   on_collision  "keep" (the projectile survives the hit) or "destroy" (it ends here)
//   can_hit       true or false: whether it may hit the target
//   on_damage     a number: the damage to deal instead (spells and enemies)
//   on_explode    false: skip the built-in blast damage
//   on_release    a number: the angle (radians) to release the payload around
// Returning nothing leaves things as they are. Any other answer is logged once.

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>

#include <sol/sol.hpp>

#include "game/Inventory/Spell.h"
#include "engine/Utility/Log.h"

namespace ms::scripting {
    // true for "keep", false for "destroy", nullopt for no answer (nil, or a call that
    // failed). Anything else is logged once as `what` and counts as no answer.
    [[nodiscard]] inline std::optional<bool> collisionAnswer(const sol::protected_function_result& result,
                                                             const std::string_view what) {
        if (!result.valid() || result.return_count() == 0) return std::nullopt;
        const auto type = result.get_type();
        if (type == sol::type::lua_nil || type == sol::type::none) return std::nullopt;
        if (type == sol::type::string) {
            const auto answer = result.get<std::string>();
            if (answer == "keep") return true;
            if (answer == "destroy") return false;
        }
        engine::logging::writeOnce<engine::logging::Level::Warn>(std::string(what) + " answer",
                                                 "{} returned something other than \"keep\", \"destroy\" or nothing; "
                                                 "the spell's stats decide",
                                                 what);
        return std::nullopt;
    }

    namespace detail {
        [[nodiscard]] inline bool noAnswer(const sol::protected_function_result& result) {
            if (!result.valid() || result.return_count() == 0) return true;
            const auto type = result.get_type();
            return type == sol::type::lua_nil || type == sol::type::none;
        }

        inline void warnAnswer(const std::string_view what, const std::string_view expected) {
            engine::logging::writeOnce<engine::logging::Level::Warn>(std::string(what) + " answer", "{} must return {} or nothing",
                                                     what, expected);
        }
    }

    // true / false; nullopt for no answer (anything else is logged once)
    [[nodiscard]] inline std::optional<bool> booleanAnswer(const sol::protected_function_result& result,
                                                           const std::string_view what) {
        if (detail::noAnswer(result)) return std::nullopt;
        if (result.get_type() == sol::type::boolean) return result.get<bool>();
        detail::warnAnswer(what, "true or false");
        return std::nullopt;
    }

    // a finite number; nullopt for no answer (anything else is logged once)
    [[nodiscard]] inline std::optional<float> numberAnswer(const sol::protected_function_result& result,
                                                           const std::string_view what) {
        if (detail::noAnswer(result)) return std::nullopt;
        if (result.get_type() == sol::type::number) {
            const auto number = result.get<double>();
            if (std::isfinite(number)) return static_cast<float>(number);
        }
        detail::warnAnswer(what, "a number");
        return std::nullopt;
    }

    // Puts a projectile hook's answer into its context, by hook name ("on_collision"...).
    // Hooks that answer nothing (on_init, on_update, on_death) are left alone.
    inline void applyHookAnswer(const std::string_view slot, const sol::protected_function_result& result,
                                inventory::ModifierContext& context, const std::string_view what) {
        if (slot == "on_collision") {
            if (const auto survives = collisionAnswer(result, what)) context.survives = *survives;
        } else if (slot == "can_hit") {
            if (const auto allowed = booleanAnswer(result, what)) context.allowed = *allowed;
        } else if (slot == "on_damage") {
            if (const auto amount = numberAnswer(result, what)) context.amount = std::max(0.f, *amount);
        } else if (slot == "on_explode") {
            if (const auto explodes = booleanAnswer(result, what)) context.explodes = *explodes;
        } else if (slot == "on_release") {
            if (const auto angle = numberAnswer(result, what)) context.releaseAngle = *angle;
        }
    }
}

#endif //METEORSHIP_HOOK_ANSWER_H
