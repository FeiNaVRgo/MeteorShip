#ifndef METEORSHIP_SCRIPTING_ACHIEVEMENTS_H
#define METEORSHIP_SCRIPTING_ACHIEVEMENTS_H

// Steam achievement rules (achievements.define, AchievementRegistry.h), checked against a
// save file the way unlock rules are (Scripting/Unlocks.h).

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <sol/sol.hpp>

namespace ms::engine::platform {
    class Steam;
}
namespace ms::scene_logic::saves {
    class Profiles;
}

namespace ms::scripting {
    // The names of the achievements whose rules say the save file has earned them, leaving
    // out those `skip` says to (already unlocked). A rule that fails is logged once and
    // counts as not yet.
    [[nodiscard]] std::vector<std::string> earnedAchievements(sol::state_view lua, scene_logic::saves::Profiles& profiles,
                                                              int index, const std::function<bool(std::string_view)>& skip);

    // Unlocks on Steam what the save file has earned and Steam hasn't unlocked yet; does
    // nothing (no rule runs) while Steam isn't there. Returns how many it unlocked.
    int checkAchievements(sol::state_view lua, scene_logic::saves::Profiles& profiles, int index,
                          engine::platform::Steam& steam);
}

#endif //METEORSHIP_SCRIPTING_ACHIEVEMENTS_H
