#include "game/Saves/UnlockRules.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "engine/Scripting/LuaCall.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/Unlocks.h"

namespace ms::saves {
    ProfileData& SaveFileRef::get() const {
        auto* profile = profiles ? profiles->get(index) : nullptr;
        if (!profile) throw std::runtime_error("this save file is gone");
        return *profile;
    }

    void checkRules(const sol::optional<sol::table>& rules, const SaveFileRef& save,
                    const std::function<std::optional<RuleGoal>(const sol::table& rule)>& goalOf) {
        if (!rules) return;
        // copied first: a check may define rules (or F5 may), which must not change the table mid-walk
        struct Rule {
            RuleGoal goal;
            sol::protected_function check;
        };
        std::vector<Rule> pending;
        for (const auto& [key, value] : *rules) {
            if (value.get_type() != sol::type::table) continue;
            const sol::table rule = value.as<sol::table>();
            const sol::optional<sol::protected_function> check = rule["check"];
            if (!check) continue;
            if (auto goal = goalOf(rule)) pending.push_back({std::move(*goal), *check});
        }
        for (const auto& [goal, check] : pending) {
            if (engine::scripting::callLua(check, goal.name, save).isTruthy()) goal.earned();
        }
    }

    int checkUnlocks(sol::state_view lua, Profiles& profiles, const int index) {
        if (!profiles.get(index)) return 0;
        int unlocked = 0;
        checkRules(lua["unlocks"]["rules"], {.profiles = &profiles, .index = index},
                   [&](const sol::table& rule) -> std::optional<RuleGoal> {
            const sol::optional<std::string> kind = rule["kind"];
            const sol::optional<std::string> id = rule["id"];
            if (!kind || !id || saves::hasUnlocked(*profiles.get(index), *kind, *id)) return std::nullopt;
            return RuleGoal{.name = "unlock rule " + *kind + " '" + *id + "'", .earned = [&, kind = *kind, id = *id] {
                if (profiles.unlock(index, kind, id)) ++unlocked;
            }};
        });
        return unlocked;
    }
}
