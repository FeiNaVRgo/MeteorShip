#ifndef METEORSHIP_HOOK_ANSWER_H
#define METEORSHIP_HOOK_ANSWER_H

// What a Lua projectile hook can answer. on_collision may return "keep" (the
// projectile survives the hit) or "destroy" (it ends here); returning nothing leaves
// the decision to the spell's piercing / penetrating stats. Every place that wraps a
// Lua hook reads the answer through collisionAnswer, so they all agree.

#include <optional>
#include <string>
#include <string_view>

#include <sol/sol.hpp>

#include "Utility/Log.h"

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
        logging::writeOnce<logging::Level::Warn>(std::string(what) + " answer",
                                                 "{} returned something other than \"keep\", \"destroy\" or nothing; "
                                                 "the spell's stats decide",
                                                 what);
        return std::nullopt;
    }
}

#endif //METEORSHIP_HOOK_ANSWER_H
