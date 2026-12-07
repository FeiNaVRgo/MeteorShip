#ifndef METEORSHIP_PROFILES_H
#define METEORSHIP_PROFILES_H

// The save files: five places for a profile (ProfileData), each with three run slots
// (RunSave). Files live in <save dir>/saves/profile_<n>/ (n from 1); a deleted save file
// is moved into the backups folder rather than removed. Every write is atomic, so a
// crash never leaves half a file. With an empty saves folder nothing is read or written.

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/SceneLogic/Saves/SaveData.h"

namespace ms::scene_logic::saves {
    // "2026-12-07 15:40", local time (UTC when the time zone can't be read)
    [[nodiscard]] std::string nowText();

    // something a save file has just unlocked, for a run to announce
    struct UnlockNews {
        int profile = -1;
        std::string kind; // "pilot", "turret", "spell"
        std::string id;
    };

    class Profiles {
        std::filesystem::path root;    // the saves folder
        std::filesystem::path backups; // where deleted save files go
        std::array<std::optional<ProfileData>, ProfileCount> profiles;
        int selectedIndex = -1;
        std::vector<UnlockNews> news;

        [[nodiscard]] std::filesystem::path folderOf(int index) const;
        [[nodiscard]] static bool validIndex(int index) { return index >= 0 && index < ProfileCount; }
        [[nodiscard]] static bool validSlot(int slot) { return slot >= 0 && slot < SlotCount; }

    public:
        Profiles(std::filesystem::path savesFolder, std::filesystem::path backupsFolder)
            : root(std::move(savesFolder)), backups(std::move(backupsFolder)) {}

        // Reads every profile.json. One that can't be read is logged and left as it is
        // (that place shows as empty, and creating a new one there moves it into backups).
        void load();

        [[nodiscard]] const std::optional<ProfileData>& at(int index) const;
        [[nodiscard]] ProfileData* get(int index);

        // A new save file in that place (an old one there goes to backups), named `name`,
        // or "Save <n>" when it is empty; written at once.
        ProfileData& create(int index, std::string name = {});
        // The save file and its runs, moved into backups.
        void erase(int index);
        // writes profile.json; false (logged) when it can't
        bool save(int index);

        // the save file the menus are in; -1 for none
        void select(int index) { selectedIndex = validIndex(index) ? index : -1; }
        [[nodiscard]] int selected() const { return selectedIndex; }

        [[nodiscard]] std::filesystem::path runFile(int index, int slot) const;
        // the run in that slot; nullopt when there is none, or (logged) it can't be read
        [[nodiscard]] std::optional<RunSave> loadRun(int index, int slot) const;
        // Writes the run, and its summary into the profile, which is saved too.
        bool saveRun(int index, int slot, const RunSave& run);
        // the slot emptied: its run file gone, the profile saved
        void eraseRun(int index, int slot);

        // Unlocks it in that save file and writes the file; true when it was locked until now,
        // and then it is also news (takeNews) for the run to announce.
        bool unlock(int index, std::string_view kind, std::string_view id);
        // what was unlocked since the last call, oldest first
        [[nodiscard]] std::vector<UnlockNews> takeNews() { return std::exchange(news, {}); }
    };
}

#endif //METEORSHIP_PROFILES_H
