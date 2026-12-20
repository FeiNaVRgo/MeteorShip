#ifndef METEORSHIP_RUNREPORT_H
#define METEORSHIP_RUNREPORT_H

// The run report, shown once the ship is lost (the view run_report.xml; its controller plays
// it out): whose run it was, its numbers, its kills and what destroyed the ship.

#include <string>
#include <vector>

#include <sol/forward.hpp>

#include "game/Run/CurrentRun.h"
#include "game/Scenes/StatIcons.h"

namespace ms::scenes {
    struct RunReport {
        std::string pilotId;
        std::string pilot;    // its name
        std::string portrait; // its picture, a sprite's name; empty without one
        std::vector<StatNumber> numbers;
        std::vector<StatTally> kills; // by kind, the most first
        StatTally lostTo;
    };

    // of a run that has just ended, at that wave
    [[nodiscard]] RunReport reportOf(Game& game, const run::CurrentRun& run, int wave);
    // into the view's model
    void writeReport(sol::table model, const RunReport& report);
}

#endif //METEORSHIP_RUNREPORT_H
