#ifndef METEORSHIP_RUNSETUP_H
#define METEORSHIP_RUNSETUP_H

#include <string>

namespace ms::scene_logic {
    // What the menus chose for the next run, read by the main scene when a run starts
    // (and again on Restart, so a restart keeps the same choices).
    struct RunSetup {
        // the pilot's id (pilots.define); empty, or one that is gone: the first pilot
        std::string pilot;
        // the save file and run slot the run is kept in (saves::Profiles); -1: a run that
        // isn't saved (started from Lua, or without a save folder)
        int profile = -1;
        int slot = -1;
        // carry on with the run saved in that slot instead of starting a new one (the main
        // scene clears it once it has, so Restart starts over)
        bool resume = false;
    };
}

#endif //METEORSHIP_RUNSETUP_H
