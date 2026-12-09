#ifndef METEORSHIP_STATS_H
#define METEORSHIP_STATS_H

// What a save file counts about its runs, and the names it counts them by.
//
// Counters are whole numbers by name, kept twice: in the save file over all its runs
// (ProfileData::counters) and in the run itself (RunSave::counters), which its report
// shows when it ends. Lua reads the save file's with save:counter(name), and a script may
// keep its own with save:add(name). A name with an id after a dot counts one thing:
// "kills.scout", "killed_by.black_hole", "deaths.rook".
//
//   kills.<enemy> / kills         enemies the ship destroyed, by kind and in all
//   destroyed.<body>              bodies the ship broke up (rocks), by kind
//   deaths / deaths.<pilot>       ships lost
//   killed_by.<cause>             what destroyed them: an enemy's id, a body's kind,
//                                 "unknown" (or "self")
//   runs.<pilot>                  runs started
//   runs_abandoned                runs given up from the run slots
//   waves_cleared[.<pilot>]       waves cleared
//   best_wave.<pilot>             the most waves one run with that pilot reached
//   best_score.<pilot>            its best score
//   best_kills                    the most kills in one run
//   longest_run                   the longest run, in seconds
//   time.<pilot>                  seconds flown
//   scrap_collected / scrap_spent scrap picked up (after the pilot's scrap_gain) and spent
//   items_bought / rerolls / repairs   in the shop
//   items_picked_up               spells and turrets picked up in space
//   damage_dealt / damage_taken   health taken from others by the ship, and from the ship
//   distance                      how far the ship flew, in world pixels

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/SceneLogic/Saves/SaveData.h"

namespace ms::scene_logic::saves {
    using Counters = std::map<std::string, int>;

    namespace counter {
        inline constexpr std::string_view Kills = "kills";
        inline constexpr std::string_view Destroyed = "destroyed";
        inline constexpr std::string_view Deaths = "deaths";
        inline constexpr std::string_view KilledBy = "killed_by";
        inline constexpr std::string_view Runs = "runs";
        inline constexpr std::string_view RunsAbandoned = "runs_abandoned";
        inline constexpr std::string_view WavesCleared = "waves_cleared";
        inline constexpr std::string_view BestWave = "best_wave";
        inline constexpr std::string_view BestScore = "best_score";
        inline constexpr std::string_view BestKills = "best_kills";
        inline constexpr std::string_view LongestRun = "longest_run";
        inline constexpr std::string_view Time = "time";
        inline constexpr std::string_view ScrapCollected = "scrap_collected";
        inline constexpr std::string_view ScrapSpent = "scrap_spent";
        inline constexpr std::string_view ItemsBought = "items_bought";
        inline constexpr std::string_view Rerolls = "rerolls";
        inline constexpr std::string_view Repairs = "repairs";
        inline constexpr std::string_view ItemsPickedUp = "items_picked_up";
        inline constexpr std::string_view DamageDealt = "damage_dealt";
        inline constexpr std::string_view DamageTaken = "damage_taken";
        inline constexpr std::string_view Distance = "distance";
    }

    // what destroyed a ship when nothing that did can be named, and when it did it itself
    inline constexpr std::string_view UnknownCause = "unknown";
    inline constexpr std::string_view SelfCause = "self";

    // how many ended runs a save file remembers (ProfileData::history)
    inline constexpr std::size_t HistoryLength = 40;

    // "kills.scout"; just the name when the id is empty
    [[nodiscard]] std::string counterKey(std::string_view name, std::string_view id);
    // 0 when it hasn't been counted
    [[nodiscard]] int counterValue(const Counters& counters, std::string_view key);
    // adds to it; nothing for an amount of 0 or less
    void addCounter(Counters& counters, std::string_view key, int amount = 1);
    // raises it to `value` when that is more ("best_*")
    void raiseCounter(Counters& counters, std::string_view key, int value);

    // Every counter "<name>.<id>" as (id, count), the largest first, then by id. For
    // "kills" that is the kills by enemy kind; the plain "kills" total isn't among them.
    [[nodiscard]] std::vector<std::pair<std::string, int>> countsOf(const Counters& counters, std::string_view name);

    // A run ended with its ship lost: the save file's records (best score and wave, runs
    // lost, deaths by pilot and by cause, the bests of the "best_*" counters) and the run
    // at the end of its history, the oldest dropped past HistoryLength.
    void recordRunLost(ProfileData& profile, RunRecord record);
}

#endif //METEORSHIP_STATS_H
