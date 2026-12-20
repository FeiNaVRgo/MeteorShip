#ifndef METEORSHIP_UNLOCKRULES_H
#define METEORSHIP_UNLOCKRULES_H

// Rules checked against a save file, what unlock rules (unlocks.rule, UnlockRegistry.h) and
// Steam achievements (Saves/Achievements.h) both are, and the save file as Lua sees it.

#include <functional>
#include <optional>
#include <string>

#include <sol/sol.hpp>

namespace ms::saves {
    class Profiles;
    struct ProfileData;
}

namespace ms::saves {
    // A save file as Lua sees it (Lua: SaveFile; game.profile, and what rules get). It
    // holds where the save file is, not the file itself, so every use finds it again, and
    // using one that was deleted raises a Lua error.
    struct SaveFileRef {
        Profiles* profiles = nullptr;
        int index = -1;

        [[nodiscard]] ProfileData& get() const;
    };

    // What a rule is for
    struct RuleGoal {
        std::string name;             // for the log, if its check fails: "unlock rule pilot 'vex'"
        std::function<void()> earned; // run when its check returns true
    };

    // Runs a Lua table of rules, { check = function(save), ... } each, against a save file that
    // is there. `goalOf` reads what a rule is for, or says nullopt to leave it out (there
    // already, or not a whole rule). A rule that fails is logged once and counts as not yet.
    void checkRules(const sol::optional<sol::table>& rules, const SaveFileRef& save,
                    const std::function<std::optional<RuleGoal>(const sol::table& rule)>& goalOf);

    // Runs the rules of everything the save file hasn't unlocked yet, and unlocks (and
    // announces, Profiles::takeNews) each whose check returns true. A rule that fails is
    // logged once and counts as not yet. Returns how many it unlocked.
    int checkUnlocks(sol::state_view lua, Profiles& profiles, int index);
}

#endif //METEORSHIP_UNLOCKRULES_H
