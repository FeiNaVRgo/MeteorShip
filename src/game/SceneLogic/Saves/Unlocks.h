#ifndef METEORSHIP_UNLOCKS_H
#define METEORSHIP_UNLOCKS_H

// What a save file has unlocked and found (ProfileData::unlocked / discovered), by kind:
// "pilot", "turret" or "spell". Something whose definition has no "locked" hint is open
// from the start and needs no unlocking. A run without a save file has everything.

#include <string_view>

#include "game/SceneLogic/Saves/SaveData.h"

namespace ms::scene_logic::saves {
    inline constexpr std::string_view PilotKind = "pilot";
    inline constexpr std::string_view TurretKind = "turret";
    inline constexpr std::string_view SpellKind = "spell";

    [[nodiscard]] bool isKnownKind(std::string_view kind);

    // whether the save file has unlocked it (open-from-the-start things aren't listed)
    [[nodiscard]] bool hasUnlocked(const ProfileData& profile, std::string_view kind, std::string_view id);
    // adds it to what the save file has unlocked; true when it wasn't there yet
    bool unlock(ProfileData& profile, std::string_view kind, std::string_view id);

    // whether the player has ever had it in this save file (picked up, bought, flown)
    [[nodiscard]] bool hasFound(const ProfileData& profile, std::string_view kind, std::string_view id);
    // true when it wasn't found before
    bool markFound(ProfileData& profile, std::string_view kind, std::string_view id);

    // Whether a run may have it: open from the start (no locked hint), no save file, or unlocked.
    [[nodiscard]] bool isAvailable(const ProfileData* profile, std::string_view kind, std::string_view id,
                                   std::string_view lockedHint);
}

#endif //METEORSHIP_UNLOCKS_H
