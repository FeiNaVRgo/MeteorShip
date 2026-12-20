// A run's own data: what it counts for itself and its save file (run::RunCounts), what
// destroyed its ship, and a new run starting over (run::CurrentRun) with the saved parts
// still reading and writing it.

#include "TestFramework.h"

#include <string>

#include "engine/ECS/Body.h"
#include "engine/ECS/ECS.h"
#include "engine/Saves/Parts.h"
#include "game/Combat/Health.h"
#include "game/Enemies/Enemy.h"
#include "game/Run/CurrentRun.h"
#include "game/Saves/SaveData.h"
#include "game/Saves/Stats.h"

using namespace ms;
using run::CurrentRun;
using run::RunCounts;

namespace {
    namespace counter = saves::counter;

    int counted(const RunCounts& counts, const std::string_view key) { return saves::counterValue(counts.getCounters(), key); }
    int counted(const saves::ProfileData& file, const std::string_view key) { return saves::counterValue(file.counters, key); }

    engine::ecs::Entity withHealth(engine::ecs::ECS& ecs, const float max) {
        const auto entity = ecs.createEntity();
        ecs.addComponent<combat::Health>(entity, combat::Health{.current = max, .max = max});
        return entity;
    }

    engine::ecs::Entity enemy(engine::ecs::ECS& ecs, const std::string& id) {
        const auto entity = withHealth(ecs, 50.f);
        ecs.addComponent<enemies::Enemy>(entity, enemies::Enemy{.definitionId = id});
        return entity;
    }
}

TEST(whole_pieces_keep_what_is_left_over) {
    run::WholePieces pieces;
    CHECK(pieces.add(0.75f) == 0);
    CHECK(pieces.add(0.75f) == 1 && pieces.left == 0.5f);
    CHECK(pieces.add(2.5f) == 3 && pieces.left == 0.f);
    CHECK(pieces.add(0.f) == 0);
}

TEST(a_run_counts_for_itself_and_for_its_save_file) {
    RunCounts counts;
    saves::ProfileData file;
    file.counters["kills"] = 10; // of earlier runs
    counts.add(&file, counter::Kills, 2);
    counts.add(nullptr, counter::Kills); // a run that isn't saved
    CHECK(counted(counts, counter::Kills) == 3 && counted(file, counter::Kills) == 12);
    counts.add(&file, counter::Rerolls, 0); // nothing to count
    CHECK(!counts.getCounters().contains("rerolls") && !file.counters.contains("rerolls"));
}

TEST(damage_is_counted_in_whole_numbers_up_to_what_there_was_to_take) {
    engine::ecs::ECS ecs;
    RunCounts counts;
    saves::ProfileData file;
    const auto ship = withHealth(ecs, 100.f);
    const auto scout = enemy(ecs, "scout");
    const auto hit = [&](const engine::ecs::Entity target, const engine::ecs::Entity source, const float amount) {
        counts.damaged(&file, ecs, ship, {.entity = target, .source = source, .amount = amount});
    };
    for (int i = 0; i < 3; ++i) hit(scout, ship, 0.5f);
    CHECK(counted(counts, counter::DamageDealt) == 1 && counted(file, counter::DamageDealt) == 1); // half a point waits
    hit(scout, ship, 0.5f);
    CHECK(counted(counts, counter::DamageDealt) == 2);
    hit(scout, ship, 1e9f); // a script's "destroy it": its 50 health
    CHECK(counted(counts, counter::DamageDealt) == 52);
    hit(scout, ship, -5.f);
    hit(scout, scout, 20.f); // not the ship's doing
    CHECK(counted(counts, counter::DamageDealt) == 52);
    hit(ship, scout, 12.f);
    CHECK(counted(counts, counter::DamageTaken) == 12 && counted(file, counter::DamageTaken) == 12);
}

TEST(distance_is_what_the_ship_flew_not_where_it_jumped) {
    RunCounts counts;
    counts.flewTo(nullptr, {1000.f, 1000.f}); // where it starts
    CHECK(counted(counts, counter::Distance) == 0);
    counts.flewTo(nullptr, {1003.f, 1004.f});
    CHECK(counted(counts, counter::Distance) == 5);
    counts.flewTo(nullptr, {2000.f, 1004.f}); // a blink
    CHECK(counted(counts, counter::Distance) == 5);
    counts.flewTo(nullptr, {2000.f, 1014.f}); // on from there
    CHECK(counted(counts, counter::Distance) == 15);
}

TEST(a_cause_is_named_by_what_it_is_or_was) {
    engine::ecs::ECS ecs;
    RunCounts counts;
    const auto ship = withHealth(ecs, 100.f);
    const auto scout = enemy(ecs, "scout");
    const auto rock = ecs.createEntity();
    ecs.addComponent<engine::ecs::Body>(rock).kind = "asteroid";
    const auto plain = ecs.createEntity();
    CHECK(counts.causeOf(ecs, ship, engine::ecs::NullEntity) == saves::UnknownCause);
    CHECK(counts.causeOf(ecs, ship, ship) == saves::SelfCause);
    CHECK(counts.causeOf(ecs, ship, scout) == "scout" && counts.causeOf(ecs, ship, rock) == "asteroid");
    CHECK(counts.causeOf(ecs, ship, plain) == saves::UnknownCause);

    // destroyed, with its shots still flying: remembered, for the last 64 of them
    counts.enemyFell(scout, "scout");
    ecs.destroyEntity(scout);
    CHECK(counts.causeOf(ecs, ship, scout) == "scout");
    for (int i = 0; i < 64; ++i) counts.enemyFell(enemy(ecs, "dart"), "dart");
    CHECK(counts.causeOf(ecs, ship, scout) == saves::UnknownCause);
}

TEST(the_ship_is_lost_to_its_killer_or_to_what_last_hit_it) {
    engine::ecs::ECS ecs;
    const auto ship = withHealth(ecs, 100.f);
    const auto scout = enemy(ecs, "scout");
    const auto warden = enemy(ecs, "warden");
    RunCounts counts;
    CHECK(counts.lostTo() == saves::UnknownCause);
    counts.damaged(nullptr, ecs, ship, {.entity = ship, .source = scout, .amount = 5.f});
    CHECK(counts.lostTo() == "scout"); // nothing better is known
    counts.shipDestroyed(ecs, ship, engine::ecs::NullEntity);
    CHECK(counts.lostTo() == "scout");
    counts.shipDestroyed(ecs, ship, warden);
    CHECK(counts.lostTo() == "warden");
}

TEST(a_new_run_starts_over_and_its_parts_follow_it) {
    CurrentRun run;
    // as SceneMain::listRunParts has them: bound once, to the run's own fields
    engine::saves::Parts parts;
    parts.add("stats", run.stats)
        .add("scrap", run.scrap)
        .add("scrap_fraction", run.scrapFraction.left)
        .add("counters", run.counts.getCounters())
        .add("shop_open", run.shopOpen)
        .add("shop_wave", run.shopWave);

    run.state = CurrentRun::State::GameOver;
    run.pilotId = "vex";
    run.player = 7;
    run.profile = run.slot = 1;
    run.savedWave = run.shopWave = 4;
    run.timeCounted = 60.f;
    run.stats = {.score = 900, .kills = 12, .timeSurvived = 61.f};
    run.scrap = 30;
    run.scrapFraction.left = 0.5f;
    run.counts.add(nullptr, counter::Kills, 12);
    run.shopOpen = run.loadoutOpen = run.newBestScore = run.overlayWasOpen = true;
    run.shopMessage = "Bought Mend";
    run.toasts.push_back({.text = "UNLOCKED", .timeLeft = 3.f});
    run.requests = {.menu = run::MenuAction::Restart, .shop = run::ShopAction{.kind = run::ShopAction::Kind::Reroll},
                    .thrown = {{.source = {inventory::SlotCollection::SpellInventory, 2}, .releasedAt = {1.f, 2.f}}}};
    const auto saved = parts.save();

    run = {};
    CHECK(run.playing() && !run.over() && run.pilotId.empty() && run.player == engine::ecs::NullEntity);
    CHECK(run.profile == -1 && run.slot == -1 && run.savedWave == 0 && run.timeCounted == 0.f);
    CHECK(run.stats.score == 0 && run.stats.kills == 0 && run.stats.timeSurvived == 0.f && !run.newBestScore);
    CHECK(run.scrap == 0 && run.scrapFraction.left == 0.f && run.counts.getCounters().empty());
    CHECK(run.counts.lostTo() == saves::UnknownCause);
    CHECK(!run.shopOpen && run.shopWave == 0 && run.shopMessage.empty() && !run.loadoutOpen && !run.overlayWasOpen);
    CHECK(run.toasts.empty() && run.requests.menu == run::MenuAction::None && !run.requests.shop && run.requests.thrown.empty());

    // the parts still mean this run: a fresh one is saved as such, and a saved one goes back in
    CHECK(parts.save().at("scrap").to_number<int>() == 0 && !parts.save().at("shop_open").as_bool());
    parts.load(saved);
    CHECK(run.scrap == 30 && run.scrapFraction.left == 0.5f && run.stats.score == 900 && run.stats.timeSurvived == 61.f);
    CHECK(counted(run.counts, counter::Kills) == 12 && run.shopOpen && run.shopWave == 4);
    CHECK(run.playing() && run.savedWave == 0); // what isn't a part stays the new run's
}