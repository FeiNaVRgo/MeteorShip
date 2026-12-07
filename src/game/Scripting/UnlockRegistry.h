#ifndef METEORSHIP_UNLOCKREGISTRY_H
#define METEORSHIP_UNLOCKREGISTRY_H

// The Lua table unlock rules are defined in (CUSTOM_ENTITIES.md, Unlocks):
//
//   unlocks.rule("pilot", "vex", function(save) return save.best_wave >= 5 end)
//
// Every file in scripts/lua/unlocks runs when the game starts (F5 runs them again; a rule
// defined again replaces the old one). The game runs the rules of what a save file hasn't
// unlocked yet whenever something happens that a rule might be waiting for (Scripting/Unlocks.h).
// Kept apart so the tests can set it up.

#include <sol/sol.hpp>

namespace ms::scripting {
    // Makes the global `unlocks` table, unless a script state already has one.
    inline void installUnlockRegistry(sol::state_view lua) {
        lua.script(R"lua(
            if unlocks then return end
            unlocks = { rules = {} }
            local KINDS = { pilot = true, turret = true, spell = true }
            -- unlocks.rule(kind, id, check): check(save) returns true once it is earned
            function unlocks.rule(kind, id, check)
                if not KINDS[kind] then
                    error("unlocks.rule: the kind must be \"pilot\", \"turret\" or \"spell\", not " .. tostring(kind), 2)
                end
                if type(id) ~= "string" or id == "" then error("unlocks.rule: the second argument must be an id", 2) end
                if type(check) ~= "function" then
                    error("unlocks.rule('" .. kind .. "', '" .. id .. "'): the third argument must be a function(save)", 2)
                end
                unlocks.rules[kind .. ":" .. id] = { kind = kind, id = id, check = check }
            end
        )lua");
    }
}

#endif //METEORSHIP_UNLOCKREGISTRY_H
