// The save file a run is kept in (run::RunSaveFile): which one, its counters and play time,
// what is found and unlocked, the records of a lost run; and a run that isn't saved, which
// may call all of it.

#include "TestFramework.h"

#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Platform/Steam.h"
#include "game/Content/Catalog.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Items/ItemTypes.h"
#include "game/Pilots/PilotRegistry.h"
#include "game/Run/RunSaveFile.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/Stats.h"
#include "game/Saves/UnlockRegistry.h"
#include "game/Saves/UnlockRules.h"
#include "game/Saves/Unlocks.h"

using namespace ms;
using inventory::ItemKind;

namespace {
    namespace counter = saves::counter;

    struct TempFolder {
        std::filesystem::path path;
        TempFolder() {
            std::random_device device;
            path = std::filesystem::temp_directory_path() / ("meteorship-run-file-test-" + std::to_string(device()));
            std::filesystem::create_directories(path);
        }
        ~TempFolder() {
            std::error_code ignore;
            std::filesystem::remove_all(path, ignore);
        }
        TempFolder(const TempFolder&) = delete;
        TempFolder& operator=(const TempFolder&) = delete;
    };

    inventory::Spell spell(const std::string& name) { return inventory::Spell{name, inventory::Projectile{}}; }

    // two spells, and a turret that comes with one of them; "cannon" is locked
    content::Catalog smallCatalog() {
        content::Catalog catalog;
        catalog.add(items::SpellDefinition{{.id = "bolt"}, "projectile", spell("Bolt")});
        catalog.add(items::SpellDefinition{{.id = "mend"}, "utility", spell("Mend")});
        catalog.add(items::TurretDefinition{
            {.id = "cannon", .locked = "Clear wave 5"}, inventory::Turret{"Cannon", std::nullopt, {.capacity = 2}}, {"bolt"}});
        return catalog;
    }

    // two save files (places 0 and 2), a pilot, and a run that is in neither yet
    struct Fixture {
        TempFolder folder;
        saves::Profiles profiles{folder.path / "saves", folder.path / "backups"};
        content::Catalog catalog = smallCatalog();
        sol::state lua;
        engine::platform::Steam steam;
        run::CurrentRun run;
        run::RunSaveFile file{run, profiles, catalog, lua, steam};

        Fixture() {
            lua.open_libraries(sol::lib::base, sol::lib::string, sol::lib::table, sol::lib::math);
            pilots::installPilotRegistry(lua);
            saves::installUnlockRegistry(lua);
            lua.new_usertype<saves::SaveFileRef>("SaveFile", sol::no_constructor, "best_wave",
                sol::readonly_property([](const saves::SaveFileRef& save) { return save.get().bestWave; }), "runs_lost",
                sol::readonly_property([](const saves::SaveFileRef& save) { return save.get().runsLost; }));
            lua.safe_script("pilots.define('rook', { name = 'Rook' }) pilots.define('vex', { name = 'Vex' })");
            profiles.create(0);
            profiles.create(2);
            run.pilotId = "rook";
        }

        saves::ProfileData& saved(const int index = 2) { return *profiles.get(index); }
        int counted(const std::string_view key) { return saves::counterValue(saved().counters, key); }
        int countedInRun(const std::string_view key) { return saves::counterValue(run.counts.getCounters(), key); }
    };

    using Ids = std::vector<std::string>;
}

TEST(a_run_is_kept_where_the_menus_chose) {
    Fixture f;
    CHECK(!f.file.data()); // not chosen yet
    f.file.choose({.profile = 2, .slot = 1});
    CHECK(f.run.profile == 2 && f.run.slot == 1 && f.file.data() == f.profiles.get(2));
    // both or neither: no save file there, or no such slot
    for (const auto& [profile, slot] : {std::pair{1, 0}, {-1, 0}, {2, -1}, {2, saves::SlotCount}}) {
        f.file.choose({.profile = profile, .slot = slot});
        CHECK(f.run.profile == -1 && f.run.slot == -1 && !f.file.data());
    }
}

TEST(a_run_is_written_into_its_slot_and_found_there) {
    Fixture f;
    f.file.choose({.profile = 2, .slot = 1});
    CHECK(!f.file.loadRun()); // nothing there yet
    f.run.stats.timeSurvived = 12.f;
    f.file.saveRun({.summary = {.pilot = "rook", .pilotName = f.file.pilotName(), .wave = 3}, .pilot = "rook", .seed = 9});
    const auto back = f.file.loadRun();
    CHECK(back && back->seed == 9 && back->summary.wave == 3 && back->summary.pilotName == "Rook");
    CHECK(f.saved().slots[1].has_value() && f.saved().playTime == 12.f); // the time so far is in too

    f.file.eraseRun();
    CHECK(!f.saved().slots[1] && !f.file.data() && f.run.slot == -1); // in no save file any more
}

TEST(play_time_is_added_once_and_the_pilots_in_whole_seconds) {
    Fixture f;
    f.file.choose({.profile = 2, .slot = 0});
    f.run.stats.timeSurvived = 10.75f;
    f.file.countPlayTime();
    f.file.countPlayTime(); // no time since
    CHECK(f.saved().playTime == 10.75f && f.counted("time.rook") == 10);
    f.run.stats.timeSurvived = 11.25f;
    f.file.leave();
    CHECK(f.saved().playTime == 11.25f && f.counted("time.rook") == 11); // the eleventh was crossed
    saves::Profiles again(f.folder.path / "saves", f.folder.path / "backups");
    again.load();
    CHECK(again.at(2) && again.at(2)->playTime == 11.25f); // written
}

TEST(a_runs_start_and_its_waves_are_recorded) {
    Fixture f;
    f.file.choose({.profile = 2, .slot = 0});
    f.file.recordStart();
    CHECK(f.saved().runsStarted == 1 && f.counted("runs.rook") == 1 && f.countedInRun("runs.rook") == 1);
    f.file.recordWaveCleared(4);
    f.file.recordWaveCleared(2); // a later run's, not as far
    CHECK(f.saved().bestWave == 4 && f.counted(counter::WavesCleared) == 2 && f.counted("waves_cleared.rook") == 2);
    CHECK(f.saved(0).runsStarted == 0 && f.saved(0).counters.empty()); // the other save file has no part in it
}

TEST(what_the_player_has_had_is_found_once) {
    Fixture f;
    f.file.choose({.profile = 2, .slot = 0});
    f.file.markPilotFound();
    f.file.markFound(*f.catalog.find(ItemKind::Turret, "cannon")); // with the spell in it
    f.file.markFound(*f.catalog.find(ItemKind::Turret, "cannon"));
    CHECK(f.saved().discovered.at("pilot") == Ids{"rook"} && f.saved().discovered.at("turret") == Ids{"cannon"});
    CHECK(f.saved().discovered.at("spell") == Ids{"bolt"});

    inventory::Inventory carried(4, 2);
    CHECK(carried.store(*f.catalog.find(ItemKind::Spell, "mend")).has_value());
    f.file.markFound(carried);
    CHECK((f.saved().discovered.at("spell") == Ids{"bolt", "mend"}));
}

TEST(locked_items_come_with_their_unlock_which_is_news) {
    Fixture f;
    CHECK(f.file.isAvailable(ItemKind::Turret, "cannon")); // a run that isn't saved has everything
    f.file.choose({.profile = 2, .slot = 0});
    CHECK(f.file.isAvailable(ItemKind::Spell, "bolt") && !f.file.isAvailable(ItemKind::Turret, "cannon"));

    f.lua.safe_script(R"lua(
        unlocks.rule("turret", "cannon", function(save) return save.best_wave >= 5 end)
        unlocks.rule("pilot", "vex", function(save) return save.best_wave >= 5 end)
        unlocks.rule("spell", "gone", function(save) return save.best_wave >= 5 end)
    )lua");
    f.file.recordWaveCleared(4);
    CHECK(f.file.takeNews().empty());
    f.file.recordWaveCleared(5); // checks the rules itself
    CHECK(f.file.isAvailable(ItemKind::Turret, "cannon"));
    CHECK(f.profiles.unlock(0, "spell", "mend")); // another save file's: not this run's news
    int named = 0;
    const auto news = f.file.takeNews();
    for (const auto& [kind, id, name] : news) {
        if (kind == "turret" && id == "cannon" && name == "Cannon") ++named;
        if (kind == "pilot" && id == "vex" && name == "Vex") ++named;
        if (kind == "spell" && id == "gone" && name == "gone") ++named; // no such spell any more: its id
    }
    CHECK(news.size() == 3 && named == 3);
    CHECK(f.file.takeNews().empty());
}

TEST(a_lost_run_is_recorded_before_it_leaves_its_save_file) {
    Fixture f;
    f.file.choose({.profile = 2, .slot = 1});
    f.lua.safe_script("unlocks.rule('pilot', 'vex', function(save) return save.runs_lost >= 1 end)");
    f.file.saveRun({.pilot = "rook"});
    f.run.stats = {.score = 900, .kills = 12, .timeSurvived = 61.f};
    f.file.count(counter::ScrapCollected, 30);
    f.file.recordLost(6);
    CHECK(f.saved().runsLost == 1 && f.saved().bestScore == 900 && f.saved().playTime == 61.f);
    CHECK(f.saved().history.size() == 1);
    if (!f.saved().history.empty()) {
        const auto& record = f.saved().history.back();
        CHECK(record.pilot == "rook" && record.pilotName == "Rook" && record.wave == 6 && record.kills == 12);
        CHECK(record.scrap == 30 && record.lostTo == saves::UnknownCause);
    }
    // what losing it unlocked is this run's news until it leaves
    CHECK(f.file.takeNews().size() == 1);
    CHECK(f.saved().slots[1].has_value());
    f.file.eraseRun();
    CHECK(!f.saved().slots[1] && !f.file.data());
}

TEST(a_run_that_isnt_saved_only_counts_for_itself) {
    Fixture f;
    f.run.pilotId = "nobody";
    f.run.stats.timeSurvived = 30.f;
    f.file.recordStart();
    f.file.recordWaveCleared(3);
    f.file.count(counter::Kills, 2);
    f.file.markPilotFound();
    f.file.markFound(*f.catalog.find(ItemKind::Spell, "bolt"));
    f.file.saveRun({.pilot = "nobody"});
    f.file.recordLost(3);
    f.file.eraseRun();
    f.file.leave();
    CHECK(!f.file.loadRun() && f.file.takeNews().empty());
    CHECK(f.countedInRun(counter::Kills) == 2 && f.countedInRun("waves_cleared.nobody") == 1);
    CHECK(f.file.pilotName() == "nobody"); // no such pilot: its id
    for (const int place : {0, 2}) {
        const auto& data = f.saved(place);
        CHECK(data.counters.empty() && data.discovered.empty() && data.history.empty() && data.playTime == 0.f && data.runsStarted == 0);
    }
}