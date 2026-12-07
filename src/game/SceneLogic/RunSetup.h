#ifndef METEORSHIP_RUNSETUP_H
#define METEORSHIP_RUNSETUP_H

#include <string>

namespace ms::scene_logic {
    // What the menus chose for the next run, read by the main scene when a run starts
    // (and again on Restart, so a restart keeps the same choices).
    struct RunSetup {
        // the pilot's id (pilots.define); empty, or one that is gone: the first pilot
        std::string pilot;
    };
}

#endif //METEORSHIP_RUNSETUP_H
