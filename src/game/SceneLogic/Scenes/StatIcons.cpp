#include "game/SceneLogic/Scenes/StatIcons.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <format>
#include <map>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Utility/AssetManager.h"
#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/Saves/Stats.h"
#include "game/Scripting/Bodies.h"
#include "game/Scripting/Pilots.h"
#include "game/SceneLogic/PilotCards.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/Screens/ItemLook.h"

namespace ms::scene_logic::scenes {
    namespace {
        std::string hex(const sf::Color color) { return std::format("#{:02x}{:02x}{:02x}{:02x}", color.r, color.g, color.b, color.a); }
    }

    std::string prettyName(const std::string_view id) {
        std::string text;
        bool wordStart = true;
        for (const char letter : id) {
            if (letter == '_' || letter == '-' || letter == '.') {
                text += ' ';
                wordStart = true;
                continue;
            }
            text += wordStart ? static_cast<char>(std::toupper(static_cast<unsigned char>(letter))) : letter;
            wordStart = false;
        }
        return text;
    }

    StatTally StatIcons::tally(const std::string_view id, const int count) const {
        const auto hasSprite = [this](const std::string_view name) {
            return !name.empty() && game.getAssetManager().findSprite(name) != nullptr;
        };
        using Shape = StatIcon::Shape;
        StatTally tally{.name = prettyName(id), .icon = {}, .count = count};
        if (id == saves::UnknownCause) {
            tally.name = "Unknown";
            return tally;
        }
        if (id == saves::SelfCause) {
            tally.name = "Own fire";
            return tally;
        }
        // an enemy kind (not Catalog::findEnemy, which stands in the first enemy for an unknown id)
        const auto& enemies = game.getCatalog().getEnemies();
        if (const auto enemy = std::ranges::find(enemies, id, &content::EnemyDefinition::id); enemy != enemies.end()) {
            if (!enemy->name.empty()) tally.name = enemy->name;
            tally.icon = {.shape = Shape::Sprite, .sprite = enemy->sprite, .tint = enemy->color.value_or(sf::Color::White)};
            if (!hasSprite(enemy->sprite)) tally.icon.shape = Shape::Unknown;
            return tally;
        }
        // a body kind: its "name", and its "icon" in its "icon_color"
        const sol::state_view lua(game.getScripts().state());
        if (const auto kind = scripting::bodyKind(lua, id)) {
            if (const sol::optional<std::string> name = (*kind)["name"]; name && !name->empty()) tally.name = *name;
            if (const sol::optional<sol::table> color = (*kind)["icon_color"]) {
                const auto channel = [&](const int index) {
                    return static_cast<std::uint8_t>(std::clamp((*color).get_or(index, 255), 0, 255));
                };
                tally.icon.tint = sf::Color(channel(1), channel(2), channel(3));
            }
            if (const sol::optional<std::string> icon = (*kind)["icon"]) {
                if (*icon == "rock") tally.icon.shape = Shape::Rock;
                else if (*icon == "hole") tally.icon.shape = Shape::Hole;
                else if (hasSprite(*icon)) tally.icon = {.shape = Shape::Sprite, .sprite = *icon, .tint = tally.icon.tint};
            }
        }
        return tally;
    }

    sol::table tallyTable(sol::state_view lua, const StatTally& tally) {
        static constexpr const char* Shapes[] = {"sprite", "rock", "hole", "unknown"};
        auto icon = lua.create_table_with("shape", Shapes[static_cast<int>(tally.icon.shape)], "tint", hex(tally.icon.tint));
        if (tally.icon.shape == StatIcon::Shape::Sprite) icon["image"] = tally.icon.sprite;
        return lua.create_table_with("name", tally.name, "count", tally.count, "icon", icon);
    }

    sol::table numberTable(sol::state_view lua, const StatNumber& number) {
        static constexpr const char* Formats[] = {"plain", "time", "distance"};
        auto table = lua.create_table_with("name", number.name, "value", number.value, "format", Formats[static_cast<int>(number.format)]);
        if (!number.note.empty()) table["note"] = number.note;
        return table;
    }

    sol::object recordTable(Game& game, sol::state_view lua, const int index) {
        namespace counter = saves::counter;
        using Format = StatNumber::Format;
        const auto* profile = game.getProfiles().get(index);
        if (!profile) return sol::make_object(lua, sol::lua_nil);
        const StatIcons icons(game);
        const auto& counters = profile->counters;
        const auto value = [&](const std::string_view key) { return static_cast<double>(saves::counterValue(counters, key)); };
        auto record = lua.create_table();
        record["name"] = profile->name;
        record["file_number"] = screens::fileNumber(std::format("save {} {}", index + 1, profile->created));
        record["created"] = profile->created.empty() ? std::string("-") : profile->created;
        record["deaths"] = std::max(profile->runsLost, saves::counterValue(counters, counter::Deaths));

        // bodies broken up, all kinds together; "rocks" when that is all they were
        int broken = 0;
        bool onlyRocks = true;
        for (const auto& [kind, count] : saves::countsOf(counters, counter::Destroyed)) {
            broken += count;
            onlyRocks = onlyRocks && icons.tally(kind, count).icon.shape == StatIcon::Shape::Rock;
        }
        // the most telling first: a small window shows only the top of the list
        const StatNumber numbers[] = {
            {.name = "TIME IN SERVICE", .value = profile->playTime, .format = Format::Time},
            {.name = "RUNS STARTED", .value = static_cast<double>(profile->runsStarted)},
            {.name = "WAVES CLEARED", .value = value(counter::WavesCleared)},
            {.name = "BEST WAVE", .value = static_cast<double>(profile->bestWave)},
            {.name = "BEST SCORE", .value = static_cast<double>(profile->bestScore)},
            {.name = "MOST KILLS IN A RUN", .value = value(counter::BestKills)},
            {.name = "LONGEST RUN", .value = value(counter::LongestRun), .format = Format::Time},
            {.name = "SCRAP RECOVERED", .value = value(counter::ScrapCollected)},
            {.name = "SCRAP SPENT", .value = value(counter::ScrapSpent)},
            {.name = "DAMAGE DEALT", .value = value(counter::DamageDealt)},
            {.name = "DAMAGE TAKEN", .value = value(counter::DamageTaken)},
            {.name = "DISTANCE FLOWN", .value = value(counter::Distance), .format = Format::Distance},
            {.name = onlyRocks ? "ROCKS BROKEN" : "BODIES BROKEN", .value = static_cast<double>(broken)},
            {.name = "ITEMS BOUGHT", .value = value(counter::ItemsBought)},
            {.name = "ITEMS RECOVERED", .value = value(counter::ItemsPickedUp)},
            {.name = "RUNS ABANDONED", .value = value(counter::RunsAbandoned)},
        };
        auto numberList = lua.create_table();
        for (const auto& number : numbers) numberList.add(numberTable(lua, number));
        record["numbers"] = numberList;

        // every enemy kind, killed or not; kinds no longer in the game but killed once too
        std::map<std::string, int, std::less<>> killed;
        for (const auto& [id, count] : saves::countsOf(counters, counter::Kills)) killed[id] = count;
        std::vector<StatTally> kills;
        for (const auto& enemy : game.getCatalog().getEnemies()) {
            const auto found = killed.find(enemy.id);
            kills.push_back(icons.tally(enemy.id, found == killed.end() ? 0 : found->second));
            if (found != killed.end()) killed.erase(found);
        }
        for (const auto& [id, count] : killed) kills.push_back(icons.tally(id, count));
        // the most killed first, the unknown ones last in the catalog's order
        std::ranges::stable_sort(kills, [](const StatTally& a, const StatTally& b) { return a.count > b.count; });
        auto killList = lua.create_table();
        for (const auto& tally : kills) killList.add(tallyTable(lua, tally));
        record["kills"] = killList;
        record["total_kills"] = saves::counterValue(counters, counter::Kills);

        auto causes = lua.create_table();
        for (const auto& [cause, count] : saves::countsOf(counters, counter::KilledBy)) causes.add(tallyTable(lua, icons.tally(cause, count)));
        record["causes"] = causes;

        auto pilots = lua.create_table();
        for (const auto& pilot : scripting::listPilots(game.getScripts().state())) {
            const auto card = describePilot(game, pilot, index);
            auto entry = lua.create_table();
            entry["name"] = pilot.name;
            entry["picture"] = card.portrait.empty() ? card.ship : card.portrait;
            entry["tint"] = card.portrait.empty() ? hex(card.shipTint) : std::string("#ffffffff");
            entry["locked"] = card.locked;
            entry["runs"] = saves::counterValue(counters, saves::counterKey(counter::Runs, pilot.id));
            entry["deaths"] = saves::counterValue(counters, saves::counterKey(counter::Deaths, pilot.id));
            entry["best_wave"] = saves::counterValue(counters, saves::counterKey(counter::BestWave, pilot.id));
            entry["time"] = saves::counterValue(counters, saves::counterKey(counter::Time, pilot.id));
            pilots.add(entry);
        }
        record["pilots"] = pilots;

        // the last runs, oldest first
        auto runs = lua.create_table();
        for (const auto& run : profile->history) {
            runs.add(lua.create_table_with("pilot_name", run.pilotName.empty() ? run.pilot : run.pilotName, "wave", run.wave, "score", run.score,
                                           "kills", run.kills, "time", run.time, "lost_to", icons.tally(run.lostTo, 1).name, "ended_at",
                                           run.endedAt));
        }
        record["runs"] = runs;
        return record;
    }
}
