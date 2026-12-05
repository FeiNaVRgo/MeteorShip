#ifndef METEORSHIP_RUNSTATS_H
#define METEORSHIP_RUNSTATS_H

namespace ms::scene_logic {
    // what this run has achieved so far; the HUD and the game over panel show it
    struct RunStats {
        int score = 0;
        int kills = 0;
        float timeSurvived = 0.f;
    };
}

#endif //METEORSHIP_RUNSTATS_H
