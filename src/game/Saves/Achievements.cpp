#include "game/Saves/Achievements.h"

#include "engine/Platform/Steam.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/UnlockRules.h"

namespace ms::saves {
    std::vector<std::string> earnedAchievements(sol::state_view lua, Profiles& profiles, const int index,
                                                const std::function<bool(std::string_view)>& skip) {
        std::vector<std::string> earned;
        if (!profiles.get(index)) return earned;
        checkRules(lua["achievements"]["rules"], {.profiles = &profiles, .index = index},
                   [&](const sol::table& rule) -> std::optional<RuleGoal> {
            const sol::optional<std::string> name = rule["name"];
            if (!name || (skip && skip(*name))) return std::nullopt;
            return RuleGoal{.name = "achievement rule '" + *name + "'", .earned = [&earned, name = *name] { earned.push_back(name); }};
        });
        return earned;
    }

    int checkAchievements(sol::state_view lua, Profiles& profiles, const int index,
                          engine::platform::Steam& steam) {
        if (!steam.available()) return 0;
        int unlocked = 0;
        const auto has = [&steam](const std::string_view name) { return steam.hasAchievement(name); };
        for (const auto& name : earnedAchievements(lua, profiles, index, has)) {
            if (steam.unlockAchievement(name)) ++unlocked;
        }
        return unlocked;
    }
}
