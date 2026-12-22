#ifndef METEORSHIP_UNLOCKREGISTRY_H
#define METEORSHIP_UNLOCKREGISTRY_H

// The Lua table unlock rules are defined in (CUSTOM_ENTITIES.md, Unlocks):
//
//   unlocks.rule("pilot", "vex", function(save) return save.best_wave >= 5 end)
//
// Every file in scripts/lua/unlocks runs when the game starts (F5 runs them again; a rule
// defined again replaces the old one). The game runs the rules of what a save file hasn't
// unlocked yet whenever something happens that a rule might be waiting for (Saves/UnlockRules.h).
// Kept apart so the tests can set it up.

#include <string>

#include <sol/sol.hpp>

#include "game/Saves/Unlocks.h"

namespace ms::saves {
    // Makes the global `unlocks` table, unless a script state already has one.
    inline void installUnlockRegistry(sol::state_view lua) {
        // what can be unlocked: isKnownKind, and all of them for the message
        const sol::protected_function install = lua.load(R"lua(
            local is_known_kind, known_kinds = ...
            if unlocks then return end
            unlocks = { rules = {} }
            -- unlocks.rule(kind, id, check): check(save) returns true once it is earned
            function unlocks.rule(kind, id, check)
                if type(kind) ~= "string" or not is_known_kind(kind) then
                    error("unlocks.rule: the kind must be " .. known_kinds .. ", not " .. tostring(kind), 2)
                end
                if type(id) ~= "string" or id == "" then error("unlocks.rule: the second argument must be an id", 2) end
                if type(check) ~= "function" then
                    error("unlocks.rule('" .. kind .. "', '" .. id .. "'): the third argument must be a function(save)", 2)
                end
                unlocks.rules[kind .. ":" .. id] = { kind = kind, id = id, check = check }
            end
        )lua");
        const auto result = install([](const std::string& kind) { return isKnownKind(kind); }, knownKinds());
        if (!result.valid()) throw sol::error(result);
    }
}

#endif //METEORSHIP_UNLOCKREGISTRY_H
