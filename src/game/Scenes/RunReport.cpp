#include "game/Scenes/RunReport.h"

#include <string_view>

#include <sol/sol.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "game/Game.h"
#include "game/Pilots/PilotCards.h"
#include "game/Pilots/Pilots.h"
#include "game/Saves/Stats.h"
#include "game/Screens/ItemLook.h"

namespace ms::scenes {
    RunReport reportOf(Game& game, const run::CurrentRun& run, const int wave) {
        using Format = StatNumber::Format;
        namespace counter = saves::counter;
        RunReport report{.pilotId = run.pilotId, .pilot = run.pilotId};
        if (const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId)) {
            report.pilot = pilot->name;
            // its portrait, else its ship
            const auto card = pilots::describePilot(game, *pilot, -1);
            report.portrait = card.portrait.empty() ? card.ship : card.portrait;
        }
        const auto& counters = run.counts.getCounters();
        const auto value = [&counters](const std::string_view key) { return static_cast<double>(saves::counterValue(counters, key)); };
        report.numbers = {
            {.name = "TIME ADRIFT", .value = run.stats.timeSurvived, .format = Format::Time},
            {.name = "WAVE REACHED", .value = static_cast<double>(wave)},
            {.name = "SCORE", .value = static_cast<double>(run.stats.score), .note = run.newBestScore ? "NEW BEST" : ""},
            {.name = "SCRAP RECOVERED", .value = value(counter::ScrapCollected)},
            {.name = "DAMAGE DEALT", .value = value(counter::DamageDealt)},
            {.name = "DISTANCE FLOWN", .value = value(counter::Distance), .format = Format::Distance},
        };
        const StatIcons icons(game);
        for (const auto& [id, kills] : saves::countsOf(counters, counter::Kills)) report.kills.push_back(icons.tally(id, kills));
        report.lostTo = icons.tally(run.counts.lostTo(), 1);
        return report;
    }

    void writeReport(sol::table model, const RunReport& report) {
        if (!model.valid()) return;
        sol::state_view lua(model.lua_state());
        model["pilot_name"] = report.pilot;
        model["file_number"] = screens::fileNumber(report.pilotId);
        if (report.portrait.empty()) model["portrait"] = sol::lua_nil;
        else model["portrait"] = report.portrait;
        auto numbers = lua.create_table();
        for (const auto& number : report.numbers) numbers.add(numberTable(lua, number));
        model["numbers"] = numbers;
        auto kills = lua.create_table();
        for (const auto& tally : report.kills) kills.add(tallyTable(lua, tally));
        model["kills"] = kills;
        model["lost_to"] = tallyTable(lua, report.lostTo);
    }
}
