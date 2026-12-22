// Save files: profiles and run slots on disk (saves::Profiles), a run's numbers coming
// back exactly, picking the waves up between two of them, and the shop's offers.

#include "TestFramework.h"

#include <cstdint>
#include <filesystem>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include <optional>

#include <boost/json.hpp>

#include "engine/Files/FileIO.h"
#include "engine/ECS/ECS.h"
#include "engine/Saves/Archive.h"
#include "engine/Saves/Parts.h"
#include "engine/Saves/SaveFile.h"
#include "engine/Saves/SavedEntity.h"
#include "game/Pilots/PilotStats.h"
#include "game/Run/RunStats.h"
#include "game/Saves/RunState.h"
#include "game/Ship/Abilities.h"
#include "game/Saves/Migrations.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/SettingsData.h"
#include "game/Run/Shop.h"
#include "game/Run/Waves.h"

using namespace ms;
using saves::Profiles;

namespace {
    // a fresh folder under the temp folder, removed when the test is done
    struct TempFolder {
        std::filesystem::path path;
        TempFolder() {
            std::random_device device;
            path = std::filesystem::temp_directory_path() / ("meteorship-save-test-" + std::to_string(device()));
            std::filesystem::create_directories(path);
        }
        ~TempFolder() {
            std::error_code ignore;
            std::filesystem::remove_all(path, ignore);
        }
        TempFolder(const TempFolder&) = delete;
        TempFolder& operator=(const TempFolder&) = delete;
    };

    std::size_t filesIn(const std::filesystem::path& folder) {
        std::error_code ignore;
        if (!std::filesystem::exists(folder, ignore)) return 0;
        return static_cast<std::size_t>(std::distance(std::filesystem::directory_iterator(folder), {}));
    }
}

TEST(save_files_are_written_read_back_and_moved_aside_when_deleted) {
    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.load();
    for (int index = 0; index < saves::ProfileCount; ++index) CHECK(!profiles.at(index));

    auto& made = profiles.create(1, "Alpha");
    CHECK(made.name == "Alpha");
    CHECK(made.slots.size() == static_cast<std::size_t>(saves::SlotCount));
    CHECK(!made.created.empty());
    made.counters["kills.scout"] = 7;
    made.bestScore = 1234;
    CHECK(profiles.save(1));
    CHECK(profiles.create(3).name == "Save 4"); // numbered from 1, like its folder

    Profiles again(folder.path / "saves", folder.path / "backups");
    again.load();
    CHECK(!again.at(0));
    CHECK(again.at(1) && again.at(1)->name == "Alpha");
    CHECK(again.at(1)->counters.at("kills.scout") == 7);
    CHECK(again.at(1)->bestScore == 1234);
    CHECK(again.at(1)->slots.size() == static_cast<std::size_t>(saves::SlotCount));

    again.select(1);
    again.erase(1);
    CHECK(!again.at(1));
    CHECK(again.selected() == -1);
    CHECK(filesIn(folder.path / "backups") == 1); // moved aside, not removed
    Profiles third(folder.path / "saves", folder.path / "backups");
    third.load();
    CHECK(!third.at(1) && third.at(3));
}

TEST(a_broken_save_file_shows_as_empty_and_is_kept_when_replaced) {
    const TempFolder folder;
    const auto file = folder.path / "saves" / "profile_2" / "profile.json";
    std::filesystem::create_directories(file.parent_path());
    CHECK(engine::files::writeTextFile(file, "{ not json"));
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.load();
    CHECK(!profiles.at(1));
    CHECK(filesIn(folder.path / "backups") == 1); // set aside when it was read
    CHECK(!std::filesystem::exists(file));
    profiles.create(1, "Fresh");
    CHECK(filesIn(folder.path / "backups") == 1); // the empty folder isn't kept as well
    CHECK(profiles.at(1)->name == "Fresh");
}

TEST(a_save_file_from_before_versions_is_set_aside) {
    const TempFolder folder;
    // what profile.json looked like before saves were versioned: the fields at the top
    const auto file = folder.path / "saves" / "profile_1" / "profile.json";
    std::filesystem::create_directories(file.parent_path());
    CHECK(engine::files::writeTextFile(file, R"({"version": 1, "name": "Old", "bestScore": 5})"));
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.load();
    CHECK(!profiles.at(0));
    CHECK(filesIn(folder.path / "backups") == 1);

    // one written now carries its version and its data apart
    profiles.create(0, "New");
    const auto written = boost::json::parse(*engine::files::tryReadTextFile(file)).as_object();
    CHECK(written.at("version").as_int64() == saves::profileFormat().version);
    CHECK(written.at("data").as_object().at("name").as_string() == "New");
}

namespace {
    struct Stats {
        int kills = 0;
        std::string pilot = "rook";
        std::vector<float> times;
        std::optional<int> best;
    };

    struct Kept {
        int count = 0;
        std::string label;
    };
}

TEST(writer_and_reader_put_values_under_keys_and_back) {
    engine::saves::Writer out;
    out["stats"] << Stats{.kills = 3, .pilot = "vex", .times = {1.5f, 2.f}, .best = 9};
    out["count"] << 7;
    const boost::json::value file = std::move(out).json();

    const engine::saves::Reader in(file);
    Stats stats;
    int count = 0;
    std::string untouched = "kept";
    in["stats"] >> stats;
    in["count"] >> count;
    in["missing"] >> untouched; // not there: left as it was
    CHECK(stats.kills == 3 && stats.pilot == "vex" && stats.times.size() == 2 && stats.best == std::optional<int>(9));
    CHECK(count == 7 && untouched == "kept");
    CHECK(in["stats"] && !in["missing"]);

    // a value that doesn't fit names where
    const auto broken = boost::json::parse(R"({"stats": {"kills": "many"}})");
    std::string message;
    try {
        engine::saves::Reader(broken)["stats"] >> stats;
    } catch (const engine::saves::JsonError& error) {
        message = error.what();
    }
    CHECK(message == "stats.kills: expected number, got string");
}

TEST(versioned_files_migrate_or_are_set_aside) {
    const TempFolder folder;
    const auto backups = folder.path / "backups";
    const engine::saves::Format format{
        .what = "test", .version = 3, .migrations = {
            {.from = 1, .apply = [](boost::json::object& file) { file["data"].as_object()["count"] = 10; }},
            {.from = 2, .apply = [](boost::json::object& file) {
                 auto& data = file["data"].as_object();
                 data["label"] = data["name"]; // renamed
                 data.erase("name");
             }},
        }};
    const auto write = [&](const std::string& name, const std::string& text) {
        CHECK(engine::files::writeTextFile(folder.path / name, text));
        return folder.path / name;
    };

    // version 1 goes through both migrations
    const auto old = engine::saves::readFile<Kept>(write("old.json", R"({"version": 1, "data": {"name": "a"}})"), format, backups);
    CHECK(old && old->count == 10 && old->label == "a");
    // the current version reads as it is; a missing file is nothing, quietly
    CHECK(engine::saves::readFile<Kept>(write("now.json", R"({"version": 3, "data": {"count": 2}})"), format, backups)->count == 2);
    CHECK(!engine::saves::readFile<Kept>(folder.path / "none.json", format, backups));
    CHECK(filesIn(backups) == 0);

    // no version (0, nothing migrates it), a newer one, and a broken one: set aside
    CHECK(!engine::saves::readFile<Kept>(write("zero.json", R"({"data": {"count": 1}})"), format, backups));
    CHECK(!engine::saves::readFile<Kept>(write("newer.json", R"({"version": 4, "data": {}})"), format, backups));
    CHECK(!engine::saves::readFile<Kept>(write("broken.json", "{ nope"), format, backups));
    CHECK(filesIn(backups) == 3);
    CHECK(!std::filesystem::exists(folder.path / "zero.json"));

    // written back with the current version
    CHECK(engine::saves::writeFile(folder.path / "out.json", format, Kept{.count = 4, .label = "b"}));
    const auto back = engine::saves::readFile<Kept>(folder.path / "out.json", format, backups);
    CHECK(back && back->count == 4 && back->label == "b");
}

TEST(settings_from_before_versions_keep_their_values) {
    const TempFolder folder;
    // settings.json as SaveState wrote it: under "settings", no version
    const auto path = folder.path / "settings.json";
    CHECK(engine::files::writeTextFile(path, R"({"settings": {"audio": {"master_volume": 0.25}, "controls": {"thrust": "Up"}}})"));
    {
        engine::saves::File<saves::SettingsData> settings(path, saves::settingsFormat(), folder.path / "backups");
        CHECK(settings->audio.master_volume == 0.25);
        CHECK(settings->controls.at("thrust") == "Up");
        CHECK(settings->graphics.bloom == saves::SettingsData{}.graphics.bloom); // left out: its default
        CHECK(settings.save());
    }
    const auto written = boost::json::parse(*engine::files::tryReadTextFile(path)).as_object();
    CHECK(written.at("version").as_int64() == 1 && !written.contains("settings"));
    engine::saves::File<saves::SettingsData> again(path, saves::settingsFormat(), folder.path / "backups");
    CHECK(again->audio.master_volume == 0.25);
    CHECK(filesIn(folder.path / "backups") == 0);
}

TEST(a_run_goes_into_its_slot_and_comes_back_the_same) {
    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.create(0);
    CHECK(!profiles.loadRun(0, 2)); // nothing there yet

    // the run's parts as a scene lists them: live values, and state behind functions
    run::RunStats stats{.score = 900, .kills = 12, .timeSurvived = 321.5f};
    saves::InventorySave inventory;
    inventory.of<inventory::Spell>() = {items::SpellSave{.id = "mend", .uses = 3}, std::nullopt};
    inventory.of<inventory::Turret>() = {items::TurretSave{.id = "repeater", .spells = {std::nullopt, items::SpellSave{.id = "ember_dart"}},
                                                           .manual = true, .mana = 40.f}};
    run::Shop::State shop{.offers = {{.item = {.kind = inventory::ItemKind::Turret, .id = "repeater"}, .sold = true}}, .rerolls = 2};
    engine::saves::Parts parts;
    parts.add("stats", stats)
        .add("inventory", inventory)
        .add("shop", [&] { return shop; }, [&](const run::Shop::State& saved) { shop = saved; });

    saves::RunSave run;
    run.summary = {.pilot = "vex", .pilotName = "Vex", .wave = 4, .score = 900, .time = 321.5f, .savedAt = "now"};
    run.pilot = "vex";
    run.seed = 0xfedc'ba98'7654'3210ULL; // past what a signed number holds
    run.origin = {7, -1};
    run.ship = {{"Health", boost::json::object{{"current", 42.5}}}};
    run.parts = parts.save();
    // scrap lying forever (JSON has no infinity: "inf"), as an unloading chunk saves it
    run.chunks = {{.coord = {-2, 3}, .generator = "open_space",
                   .entities = {{.recipe = {.kind = "scrap", .seed = 0xffff'ffff'ffff'fff0ULL},
                                 .components = {{"Pickup", boost::json::object{{"scrap", 5},
                                                                               {"lifeLeft", engine::saves::encode(std::numeric_limits<float>::infinity())}}}}}}}};
    CHECK(profiles.saveRun(0, 2, run));
    CHECK(profiles.at(0)->slots[2] && profiles.at(0)->slots[2]->pilotName == "Vex");

    Profiles again(folder.path / "saves", folder.path / "backups");
    again.load();
    CHECK(again.at(0)->slots[2] && again.at(0)->slots[2]->wave == 4); // the card needs no run file
    const auto back = again.loadRun(0, 2);
    CHECK(back.has_value());
    if (back) {
        CHECK(back->seed == run.seed && back->origin == run.origin);
        CHECK(back->ship.at("Health").as_object().at("current").as_double() == 42.5);

        // the parts, back into the values they came from
        stats = {};
        inventory = {};
        shop = {};
        parts.load(back->parts);
        CHECK(stats.score == 900 && stats.kills == 12 && stats.timeSurvived == 321.5f);
        CHECK(shop.rerolls == 2 && shop.offers.size() == 1 && shop.offers[0].sold);
        CHECK(shop.offers[0].item.kind == inventory::ItemKind::Turret && shop.offers[0].item.id == "repeater");
        const auto& spells = inventory.of<inventory::Spell>();
        const auto& turrets = inventory.of<inventory::Turret>();
        CHECK(spells.size() == 2 && spells[0] && spells[0]->uses == 3 && !spells[1]);
        CHECK(turrets.size() == 1 && turrets[0]->manual && turrets[0]->mana == 40.f);
        CHECK(turrets[0]->spells.size() == 2 && !turrets[0]->spells[0]);
        CHECK(back->chunks.size() == 1 && back->chunks[0].coord.x == -2 && back->chunks[0].generator == "open_space");
        const auto& scrap = back->chunks[0].entities.at(0);
        CHECK(scrap.recipe.kind == "scrap" && scrap.recipe.seed == 0xffff'ffff'ffff'fff0ULL);
        const auto* pickup = scrap.components.if_contains("Pickup");
        CHECK(pickup && pickup->as_object().at("scrap").as_int64() == 5);
        // read back as the float it was
        CHECK(pickup && engine::saves::decode<float>(pickup->as_object().at("lifeLeft")) == std::numeric_limits<float>::infinity());
    }

    again.eraseRun(0, 2);
    CHECK(!again.at(0)->slots[2]);
    CHECK(!again.loadRun(0, 2));
}

TEST(run_parts_load_in_order_and_keep_what_doesnt_fit) {
    run::RunStats stats{.score = 3};
    int scrap = 1;
    std::string random = "x";
    std::vector<std::string> order;
    engine::saves::Parts parts;
    parts.add("stats", stats)
        .add("scrap", scrap)
        .add("random", [&] { return random; }, [&](const std::string& saved) {
            order.push_back("random");
            random = saved;
        });
    CHECK(parts.size() == 3);

    // a part that doesn't fit is left as it was, all of it; the others still load
    parts.load(boost::json::object{{"stats", boost::json::object{{"score", 10}, {"kills", "many"}}},
                                   {"scrap", 7},
                                   {"random", "y"}});
    CHECK(stats.score == 3); // not 10: all of it or nothing
    CHECK(scrap == 7 && random == "y" && order.size() == 1);

    // one the file leaves out keeps what it has, and its setter isn't called
    parts.load(boost::json::object{{"scrap", 9}});
    CHECK(scrap == 9 && random == "y" && order.size() == 1);
}

TEST(the_ship_keeps_its_saved_components_and_its_abilities_their_functions) {
    engine::ecs::ECS ecs;
    const auto ship = ecs.createEntity();
    ecs.addComponent<pilots::PilotStats>(ship, pilots::PilotStats{.damage = 1.5f});
    ecs.addComponent<ship::Abilities>(ship).list.push_back(
        {.name = "Blink", .cooldown = 4.f, .remaining = 1.25f, .active = 0.5f});
    const auto saved = engine::saves::saveComponents(ecs, ship);
    CHECK(saved.contains("PilotStats") && saved.contains("Abilities"));

    // a new ship, made from the pilot again: its abilities have their functions
    const auto made = ecs.createEntity();
    int used = 0;
    auto& fresh = ecs.addComponent<ship::Abilities>(made);
    fresh.list.push_back({.name = "Blink", .cooldown = 4.f, .use = [&used](ship::AbilityContext&) { return ++used > 0; }});
    fresh.list.push_back({.name = "Dash", .cooldown = 2.f});
    engine::saves::loadComponents(ecs, made, saved);
    const auto& back = ecs.getComponent<ship::Abilities>(made);
    CHECK(back.list.size() == 2);
    CHECK(back.find("Blink")->remaining == 1.25f && back.find("Blink")->active == 0.5f);
    CHECK(back.find("Blink")->use && back.find("Blink")->cooldown == 4.f);
    CHECK(back.find("Dash")->remaining == 0.f);
    // one it had none of: made from its default, then the saved fields
    CHECK(ecs.hasComponent<pilots::PilotStats>(made) && ecs.getComponent<pilots::PilotStats>(made).damage == 1.5f);
}

TEST(waves_pick_up_between_two_waves) {
    using run::Wave;
    using run::WaveEntry;
    const run::WavePlan plan{.waves = {Wave{.entries = {WaveEntry{.enemy = "a"}}, .pause = 3.f},
                                               Wave{.entries = {WaveEntry{.enemy = "b"}}, .pause = 5.f}}};
    run::WaveDirector director;
    director.resume(plan, {.waveIndex = 1, .loop = 2, .wavesStarted = 5, .pauseLeft = 1.5f});
    CHECK(director.waveNumber() == 5);
    CHECK(director.betweenWaves());
    CHECK(director.pauseRemaining() == 1.5f);
    const auto progress = director.progress();
    CHECK(progress.waveIndex == 1 && progress.loop == 2);

    // the pause runs out: the saved next wave starts
    std::vector<run::SpawnRequest> spawns;
    director.update(2.f, 0, spawns);
    CHECK(director.waveNumber() == 6);
    // (round 3 has more of them: counts grow each time round)
    CHECK(!spawns.empty() && spawns[0].enemy == "b");

    // a wave file that got shorter: the next round starts
    director.resume(plan, {.waveIndex = 7, .loop = 0, .wavesStarted = 9, .pauseLeft = 0.f});
    CHECK(director.progress().waveIndex == 0 && director.progress().loop == 1);
}

TEST(the_shop_gets_its_saved_offers_back) {
    using inventory::ItemKind;
    run::Shop shop;
    shop.setCatalog({{ItemKind::Spell, "mend", "Mend", 50}, {ItemKind::Turret, "repeater", "Repeater", 70}});
    shop.restore({.offers = {{.item = {.kind = ItemKind::Turret, .id = "repeater"}, .sold = true},
                             {.item = {.kind = ItemKind::Spell, .id = "gone"}, .sold = false},
                             {.item = {.kind = ItemKind::Spell, .id = "mend"}, .sold = false}},
                  .rerolls = 2});
    const auto& offers = shop.getOffers();
    CHECK(offers.size() == 2); // the one the catalog lost is left out
    CHECK(offers[0].item.name == "Repeater" && offers[0].item.price == 70 && offers[0].sold);
    CHECK(offers[1].item.id == "mend" && !offers[1].sold);
    CHECK(shop.getRerolls() == 2);
    CHECK(shop.rerollPrice() == run::Shop::FirstRerollPrice + 2 * run::Shop::RerollPriceStep);
}
