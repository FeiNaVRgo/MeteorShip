#include "game/Scripting/Achievements.h"

#include "engine/Platform/Steam.h"
#include "engine/Scripting/LuaCall.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/Scripting/Unlocks.h"

namespace ms::scripting {
    std::vector<std::string> earnedAchievements(sol::state_view lua, scene_logic::saves::Profiles& profiles, const int index,
                                                const std::function<bool(std::string_view)>& skip) {
        std::vector<std::string> earned;
        if (!profiles.get(index)) return earned;
        const sol::optional<sol::table> rules = lua["achievements"]["rules"];
        if (!rules) return earned;
        // copied first: a check may define rules (or F5 may), which must not change the table mid-walk
        struct Rule {
            std::string name;
            sol::protected_function check;
        };
        std::vector<Rule> pending;
        for (const auto& [key, value] : *rules) {
            if (value.get_type() != sol::type::table) continue;
            const sol::table rule = value.as<sol::table>();
            const sol::optional<std::string> name = rule["name"];
            const sol::optional<sol::protected_function> check = rule["check"];
            if (!name || !check || (skip && skip(*name))) continue;
            pending.push_back({*name, *check});
        }
        const SaveFileRef save{.profiles = &profiles, .index = index};
        for (const auto& [name, check] : pending) {
            const auto result = check(save);
            if (!engine::scripting::checkLuaResult(result, "achievement rule '" + name + "'")) continue;
            const sol::object answer = result;
            const bool met = answer.valid() && answer.get_type() != sol::type::lua_nil &&
                             !(answer.get_type() == sol::type::boolean && !answer.as<bool>());
            if (met) earned.push_back(name);
        }
        return earned;
    }

    int checkAchievements(sol::state_view lua, scene_logic::saves::Profiles& profiles, const int index,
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
