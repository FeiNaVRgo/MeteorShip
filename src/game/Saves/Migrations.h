#ifndef METEORSHIP_MIGRATIONS_H
#define METEORSHIP_MIGRATIONS_H

// The versions of the game's files and what brings an older one up to date
// (engine/Saves/SaveFile.h). Changing what a file holds in a way an old file can't be read
// into (a renamed or moved field; adding one needs nothing) means: raise the version here
// and add a migration from the old one to Migrations.cpp. A file no migration reaches is
// moved into the backups folder and read as missing.
//
// tests/data/runs has a run file of each version from 3 on, which must go on loading
// (tests/SavedRunTests.cpp): a new version adds one, and the old ones stay as they are.

#include "engine/Saves/SaveFile.h"

namespace ms::saves {
    // settings.json: SettingsData
    [[nodiscard]] const engine::saves::Format& settingsFormat();
    // saves/profile_<n>/profile.json: ProfileData
    [[nodiscard]] const engine::saves::Format& profileFormat();
    // saves/profile_<n>/run_<n>.json: RunSave
    [[nodiscard]] const engine::saves::Format& runFormat();
}

#endif //METEORSHIP_MIGRATIONS_H
