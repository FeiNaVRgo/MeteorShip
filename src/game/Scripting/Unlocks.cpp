#include "game/Scripting/Unlocks.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "engine/Scripting/LuaCall.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Unlocks.h"

namespace ms::scripting {
    scene_logic::saves::ProfileData& SaveFileRef::get() const {
        auto* profile = profiles ? profiles->get(index) : nullptr;
        if (!profile) throw std::runtime_error("this save file is gone");
        return *profile;
    }

    int checkUnlocks(sol::state_view lua, scene_logic::saves::Profiles& profiles, const int index) {
        if (!profiles.get(index)) return 0;
        const sol::optional<sol::table> rules = lua["unlocks"]["rules"];
        if (!rules) return 0;
        // copied first: a check may define rules (or F5 may), which must not change the table mid-walk
        struct Rule {
            std::string kind;
            std::string id;
            sol::protected_function check;
        };
        std::vector<Rule> pending;
        for (const auto& [key, value] : *rules) {
            if (value.get_type() != sol::type::table) continue;
            const sol::table rule = value.as<sol::table>();
            const sol::optional<std::string> kind = rule["kind"];
            const sol::optional<std::string> id = rule["id"];
            const sol::optional<sol::protected_function> check = rule["check"];
            if (!kind || !id || !check) continue;
            if (scene_logic::saves::hasUnlocked(*profiles.get(index), *kind, *id)) continue;
            pending.push_back({*kind, *id, *check});
        }
        int unlocked = 0;
        const SaveFileRef save{.profiles = &profiles, .index = index};
        for (const auto& [kind, id, check] : pending) {
            const auto result = check(save);
            if (!engine::scripting::checkLuaResult(result, "unlock rule " + kind + " '" + id + "'")) continue;
            const sol::object answer = result;
            const bool earned = answer.valid() && answer.get_type() != sol::type::lua_nil &&
                                !(answer.get_type() == sol::type::boolean && !answer.as<bool>());
            if (earned && profiles.unlock(index, kind, id)) ++unlocked;
        }
        return unlocked;
    }
}
