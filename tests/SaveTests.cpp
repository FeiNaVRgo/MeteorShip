// Save files: profiles and run slots on disk (saves::Profiles), a run's numbers coming
// back exactly, picking the waves up between two of them, and the shop's offers.

#include "TestFramework.h"

#include <cstdint>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#include "engine/Utility/FileIO.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Shop.h"
#include "game/SceneLogic/Waves.h"

using namespace ms;
using scene_logic::saves::Profiles;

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
    for (int index = 0; index < scene_logic::saves::ProfileCount; ++index) CHECK(!profiles.at(index));

    auto& made = profiles.create(1, "Alpha");
    CHECK(made.name == "Alpha");
    CHECK(made.slots.size() == static_cast<std::size_t>(scene_logic::saves::SlotCount));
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
    CHECK(again.at(1)->slots.size() == static_cast<std::size_t>(scene_logic::saves::SlotCount));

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
    CHECK(engine::utility::writeTextFile(file, "{ not json"));
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.load();
    CHECK(!profiles.at(1));
    profiles.create(1, "Fresh");
    CHECK(filesIn(folder.path / "backups") == 1);
    CHECK(profiles.at(1)->name == "Fresh");
}

TEST(a_run_goes_into_its_slot_and_comes_back_the_same) {
    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.create(0);
    CHECK(!profiles.loadRun(0, 2)); // nothing there yet

    scene_logic::saves::RunSave run;
    run.summary = {.pilot = "vex", .pilotName = "Vex", .wave = 4, .score = 900, .time = 321.5f, .savedAt = "now"};
    run.pilot = "vex";
    run.seed = 0xfedc'ba98'7654'3210ULL; // past what a signed number holds
    run.random = "1 2 3";
    run.wavesStarted = 4;
    run.pauseLeft = 2.5f;
    run.shopOpen = true;
    run.shopOffers = {{.turret = true, .id = "repeater", .sold = true}};
    run.ship.abilities = {{.name = "Blink", .remaining = 1.25f, .active = 0.f}};
    run.spells = {scene_logic::saves::SpellSave{.id = "mend", .uses = 3}, std::nullopt};
    run.turrets = {scene_logic::saves::TurretSave{.id = "repeater", .spells = {std::nullopt, scene_logic::saves::SpellSave{.id = "ember_dart"}},
                                                  .manual = true, .mana = 40.f}};
    run.chunks = {{.x = -2, .y = 3, .generator = "open_space",
                   .entities = {{.kind = 3, .position = {10.f, -4.f}, .life = 6.f,
                                 .item = scene_logic::saves::ItemSave{.spell = scene_logic::saves::SpellSave{.id = "keen_edge"}}}}}};
    CHECK(profiles.saveRun(0, 2, run));
    CHECK(profiles.at(0)->slots[2] && profiles.at(0)->slots[2]->pilotName == "Vex");

    Profiles again(folder.path / "saves", folder.path / "backups");
    again.load();
    CHECK(again.at(0)->slots[2] && again.at(0)->slots[2]->wave == 4); // the card needs no run file
    const auto back = again.loadRun(0, 2);
    CHECK(back.has_value());
    if (back) {
        CHECK(back->seed == run.seed);
        CHECK(back->random == "1 2 3" && back->pauseLeft == 2.5f && back->shopOpen);
        CHECK(back->shopOffers.size() == 1 && back->shopOffers[0].turret && back->shopOffers[0].sold);
        CHECK(back->ship.abilities.size() == 1 && back->ship.abilities[0].remaining == 1.25f);
        CHECK(back->spells.size() == 2 && back->spells[0] && back->spells[0]->uses == 3 && !back->spells[1]);
        CHECK(back->turrets.size() == 1 && back->turrets[0]->manual && back->turrets[0]->mana == 40.f);
        CHECK(back->turrets[0]->spells.size() == 2 && !back->turrets[0]->spells[0]);
        CHECK(back->chunks.size() == 1 && back->chunks[0].x == -2 && back->chunks[0].generator == "open_space");
        const auto& item = back->chunks[0].entities.at(0);
        CHECK(item.kind == 3 && item.life == 6.f && item.position.y == -4.f);
        CHECK(item.item && item.item->spell && item.item->spell->id == "keen_edge");
    }

    again.eraseRun(0, 2);
    CHECK(!again.at(0)->slots[2]);
    CHECK(!again.loadRun(0, 2));
}

TEST(waves_pick_up_between_two_waves) {
    using scene_logic::Wave;
    using scene_logic::WaveEntry;
    const scene_logic::WavePlan plan{.waves = {Wave{.entries = {WaveEntry{.enemy = "a"}}, .pause = 3.f},
                                               Wave{.entries = {WaveEntry{.enemy = "b"}}, .pause = 5.f}}};
    scene_logic::WaveDirector director;
    director.resume(plan, {.waveIndex = 1, .loop = 2, .wavesStarted = 5, .pauseLeft = 1.5f});
    CHECK(director.waveNumber() == 5);
    CHECK(director.betweenWaves());
    CHECK(director.pauseRemaining() == 1.5f);
    const auto progress = director.progress();
    CHECK(progress.waveIndex == 1 && progress.loop == 2);

    // the pause runs out: the saved next wave starts
    std::vector<scene_logic::SpawnRequest> spawns;
    director.update(2.f, 0, spawns);
    CHECK(director.waveNumber() == 6);
    // (round 3 has more of them: counts grow each time round)
    CHECK(!spawns.empty() && spawns[0].enemy == "b");

    // a wave file that got shorter: the next round starts
    director.resume(plan, {.waveIndex = 7, .loop = 0, .wavesStarted = 9, .pauseLeft = 0.f});
    CHECK(director.progress().waveIndex == 0 && director.progress().loop == 1);
}

TEST(the_shop_gets_its_saved_offers_back) {
    using scene_logic::ShopItemKind;
    scene_logic::Shop shop;
    shop.setCatalog({{ShopItemKind::Spell, "mend", "Mend", 50}, {ShopItemKind::Turret, "repeater", "Repeater", 70}});
    shop.restore({{.item = {.kind = ShopItemKind::Turret, .id = "repeater"}, .sold = true},
                  {.item = {.kind = ShopItemKind::Spell, .id = "gone"}, .sold = false},
                  {.item = {.kind = ShopItemKind::Spell, .id = "mend"}, .sold = false}},
                 2);
    const auto& offers = shop.getOffers();
    CHECK(offers.size() == 2); // the one the catalog lost is left out
    CHECK(offers[0].item.name == "Repeater" && offers[0].item.price == 70 && offers[0].sold);
    CHECK(offers[1].item.id == "mend" && !offers[1].sold);
    CHECK(shop.getRerolls() == 2);
    CHECK(shop.rerollPrice() == scene_logic::Shop::FirstRerollPrice + 2 * scene_logic::Shop::RerollPriceStep);
}
