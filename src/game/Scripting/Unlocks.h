#ifndef METEORSHIP_SCRIPTING_UNLOCKS_H
#define METEORSHIP_SCRIPTING_UNLOCKS_H

// Unlock rules (unlocks.rule, UnlockRegistry.h) and the save file as Lua sees it.

#include <sol/sol.hpp>

namespace ms::scene_logic::saves {
    class Profiles;
    struct ProfileData;
}

namespace ms::scripting {
    // A save file as Lua sees it (Lua: SaveFile; game.profile, and what rules get). It
    // holds where the save file is, not the file itself, so every use finds it again, and
    // using one that was deleted raises a Lua error.
    struct SaveFileRef {
        scene_logic::saves::Profiles* profiles = nullptr;
        int index = -1;

        [[nodiscard]] scene_logic::saves::ProfileData& get() const;
    };

    // Runs the rules of everything the save file hasn't unlocked yet, and unlocks (and
    // announces, Profiles::takeNews) each whose check returns true. A rule that fails is
    // logged once and counts as not yet. Returns how many it unlocked.
    int checkUnlocks(sol::state_view lua, scene_logic::saves::Profiles& profiles, int index);
}

#endif //METEORSHIP_SCRIPTING_UNLOCKS_H
