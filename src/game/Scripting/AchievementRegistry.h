#ifndef METEORSHIP_ACHIEVEMENTREGISTRY_H
#define METEORSHIP_ACHIEVEMENTREGISTRY_H

// The Lua table Steam achievement rules are defined in (CUSTOM_ENTITIES.md, Achievements):
//
//   achievements.define("FIRST_BLOOD", function(save) return save:counter("kills") >= 1 end)
//
// The name is the achievement's API name on the Steamworks site. Every file in
// scripts/lua/achievements runs when the game starts (F5 runs them again; a rule defined
// again replaces the old one). A run checks the rules of what Steam hasn't unlocked yet
// whenever it checks unlocks (Scripting/Achievements.h); without Steam it never does.
// Kept apart so the tests can set it up.

#include <sol/sol.hpp>

namespace ms::scripting {
    // Makes the global `achievements` table, unless a script state already has one.
    inline void installAchievementRegistry(sol::state_view lua) {
        lua.script(R"lua(
            if achievements then return end
            achievements = { rules = {} }
            -- achievements.define(name, check): check(save) returns true once it is earned
            function achievements.define(name, check)
                if type(name) ~= "string" or name == "" then
                    error("achievements.define: the first argument must be the achievement's API name", 2)
                end
                if type(check) ~= "function" then
                    error("achievements.define('" .. name .. "'): the second argument must be a function(save)", 2)
                end
                achievements.rules[name] = { name = name, check = check }
            end
        )lua");
    }
}

#endif //METEORSHIP_ACHIEVEMENTREGISTRY_H
