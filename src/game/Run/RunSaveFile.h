#ifndef METEORSHIP_RUNSAVEFILE_H
#define METEORSHIP_RUNSAVEFILE_H

// The save file a run is kept in (saves::Profiles), and all a run does to it while it goes:
// its counters and play time, what the player has found, what that unlocks, its run in the
// slot, and the records once the ship is lost. A run that isn't saved (started from Lua, or
// without a save folder) has none; everything here is fine to call then, and only the run's
// own counters go up.
//
// What a saved run holds is put together by RunSaver.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <sol/forward.hpp>

#include "game/Inventory/ItemKind.h"
#include "game/Run/CurrentRun.h"
#include "game/Run/RunSetup.h"
#include "game/Saves/SaveData.h"

namespace ms::content {
    class Catalog;
}

namespace ms::engine::platform {
    class Steam;
}

namespace ms::inventory {
    class Item;
}

namespace ms::saves {
    class Profiles;
}

namespace ms::run {
    class RunSaveFile {
        CurrentRun& run; // its profile and slot say where
        saves::Profiles& profiles;
        const content::Catalog& catalog;
        sol::state& lua; // the pilots, and the unlock and achievement rules
        engine::platform::Steam& steam;

        void markFound(std::string_view kind, std::string_view id);

    public:
        // what it is given must outlive it
        RunSaveFile(CurrentRun& run, saves::Profiles& profiles, const content::Catalog& catalog, sol::state& lua,
                    engine::platform::Steam& steam)
            : run(run), profiles(profiles), catalog(catalog), lua(lua), steam(steam) {}

        // the save file and slot the menus chose for the run: none when either isn't there
        void choose(const RunSetup& setup);
        // nullptr for a run that isn't saved
        [[nodiscard]] saves::ProfileData* data() const;

        // ---- its slot ----
        // the run saved there; nullopt (logged) when there is none to carry on with
        [[nodiscard]] std::optional<saves::RunSave> loadRun() const;
        // writes the run into it, and the save file with its play time so far
        void saveRun(const saves::RunSave& saved);
        // the run is over: the slot is free again (and the save file is written), and the run
        // is in no save file any more
        void eraseRun();
        // the run is left: the slot keeps it as it was last saved, and the save file the time
        // played since
        void leave();

        // ---- counters and records (saves/Stats.h) ----
        // adds to the run's counter and the save file's
        void count(std::string_view key, int amount = 1);
        // adds the play time since the last call (not written yet)
        void countPlayTime();
        void recordStart();
        void recordWaveCleared(int wave);
        // the ship was lost in that wave
        void recordLost(int wave);
        // the pilot's name, or its id when it is gone
        [[nodiscard]] std::string pilotName() const;

        // ---- unlocks (saves/Unlocks.h, unlocks.rule) ----
        // whether loot and the shop may give it: open from the start, or unlocked
        [[nodiscard]] bool isAvailable(inventory::ItemKind kind, std::string_view id) const;
        // notes that the player had it (the collection shows it as found)
        void markPilotFound();
        void markFound(const inventory::Spell& spell);
        void markFound(const inventory::Turret& turret); // and the spells in it
        void markFound(const inventory::Item& item);
        void markFound(const inventory::Inventory& inventory); // everything it holds
        // Runs the unlock rules, and Steam's achievement rules by the same save file; what they
        // unlock is news.
        void checkUnlocks();
        struct News {
            std::string kind; // "pilot", "turret", "spell"
            std::string id;
            std::string name; // what the player knows it as
        };
        // what it has unlocked since the last call, oldest first
        [[nodiscard]] std::vector<News> takeNews();
    };
}

#endif //METEORSHIP_RUNSAVEFILE_H
