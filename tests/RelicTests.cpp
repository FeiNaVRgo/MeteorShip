// The relics there are, from their own files and scripts (assets/entities/relics,
// scripts/lua/relics), on a ship that holds them: that each does what its description says, and
// its card shows it. What any trait does is in TraitTests.cpp.

#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>

#include <boost/json.hpp>

#include "RelicShip.h"
#include "engine/Files/JsonFields.h"
#include "engine/Saves/SavedEntity.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/LoadContext.h"
#include "game/Inventory/InventoryEvents.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Pilots/PilotStats.h"
#include "game/Run/Shop.h"
#include "game/Ship/ShipEvents.h"

using namespace ms;
using inventory::ItemKind;
using Relics = test::RelicShip;

TEST(coolant_loop_trades_hull_for_fire_rate) {
    Relics relics;
    CHECK(relics.card("coolant_loop") == "HULL -10%, FIRE RATE +15%");
    relics.take("coolant_loop");
    CHECK(relics.health(relics.ship).max == 90.f && relics.health(relics.ship).current == 90.f);
    CHECK(ship::statsOf(relics.ecs, relics.ship).fireRate == 1.15f);
}

TEST(salvage_heart_repairs_on_every_tenth_kill) {
    Relics relics;
    CHECK(relics.card("salvage_heart").empty()); // its description says it all
    relics.take("salvage_heart");
    auto& health = relics.health(relics.ship);
    health.current = 50.f;
    relics.kill(9);
    CHECK(health.current == 50.f && relics.shown() == 0);
    relics.kill(1);
    CHECK(health.current == 55.f && relics.shown() > 0);
    relics.kill(10);
    CHECK(health.current == 60.f);
    // never above what it can have
    health.current = 98.f;
    relics.kill(10);
    CHECK(health.current == 100.f);

    // the count goes on where it was after a run is carried on
    health.current = 50.f;
    relics.kill(7);
    const auto saved = engine::saves::saveComponents(relics.ecs, relics.ship);
    relics.ship = relics.makeShip();
    relics.ecs.addComponent<engine::ecs::Transform>(relics.ship);
    relics.wear(relics.ship);
    engine::saves::loadComponents(relics.ecs, relics.ship, saved);
    relics.kill(2);
    CHECK(relics.health(relics.ship).current == 50.f);
    relics.kill(1);
    CHECK(relics.health(relics.ship).current == 55.f);
}

TEST(phase_shell_keeps_the_ship_from_harm_for_a_moment) {
    Relics relics;
    CHECK(relics.card("phase_shell") == "Ability Phase Shell, Lasts 1.5 s, Cooldown 20 s");
    relics.take("phase_shell");
    auto* shell = relics.abilities(relics.ship).find("Phase Shell");
    CHECK(shell != nullptr);
    if (!shell) return;
    CHECK(shell->action == "ability_1"); // this ship has no pilot with abilities of its own
    const auto use = [&] {
        ship::AbilityContext context{.world = relics.world, .entity = relics.ship, .name = shell->name, .cooldown = shell->cooldown,
                                     .duration = ship::durationOf(*shell), .trait = shell->owner.get()};
        CHECK(shell->use(context));
        return context.duration;
    };
    CHECK(use() == 1.5f);
    CHECK(relics.health(relics.ship).invulnerableFor == 1.5f && relics.shown() > 0);
    CHECK(!relics.health(relics.ship).applyDamage(30.f));
    // longer when it is stronger, and never shorter than what the ship has already
    relics.traits(relics.ship).items[0]->strength = 2.f;
    CHECK(use() == 3.f && relics.health(relics.ship).invulnerableFor == 3.f);
    relics.health(relics.ship).invulnerableFor = 5.f;
    (void)use();
    CHECK(relics.health(relics.ship).invulnerableFor == 5.f);
}

TEST(a_relic_shows_its_origin_and_quality) {
    Relics relics;
    const auto* shell = relics.catalog.find(ItemKind::Relic, "phase_shell");
    CHECK(shell != nullptr);
    if (!shell) return;
    const auto info = items::describe(*shell);
    CHECK(info.kind == "Relic" && info.label == "Cosmic relic" && info.look == "cosmic");
    CHECK(info.quality && info.quality->name == "Rare" && info.quality->rank == 3);
}

TEST(a_relics_quality_says_what_it_costs_and_how_often_it_turns_up) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    engine::assets::AssetManager assets;
    const content::LoadContext context{.scripts = scripts, .assets = assets};
    const auto read = [&](boost::json::object says) {
        says["id"] = says["name"] = "sample";
        says["stats"] = boost::json::object{};
        const engine::files::json::Reader file(says, "sample.json");
        // (what every item's file says is read before: DefinitionLoader)
        return items::ItemType<inventory::Relic>::read(file, engine::files::json::readFields<content::ItemDefinition>(file), context);
    };
    const auto of = [&](const inventory::RelicQuality quality) {
        return read({{"origin", "fire"}, {"quality", engine::core::enumName(quality)}});
    };
    constexpr auto qualities = engine::core::enumValues<inventory::RelicQuality>;
    for (std::size_t i = 1; i < qualities.size(); ++i) {
        const auto plainer = of(qualities[i - 1]);
        const auto better = of(qualities[i]);
        CHECK(better.price > plainer.price && plainer.price > 0);
        // it starts no sooner, and against the plainer one it turns up more and more
        for (int tier = 0; tier <= content::MaxLootTier; ++tier) {
            const float before = better.spawn.weightAt(tier), against = plainer.spawn.weightAt(tier);
            CHECK(before == 0.f || against > 0.f);
            if (tier == content::MaxLootTier || !(against > 0.f)) continue;
            CHECK(better.spawn.weightAt(tier + 1) / plainer.spawn.weightAt(tier + 1) >= before / against);
        }
    }
    // the best is the rarest wherever it turns up, and it does in the end
    const auto mythic = of(inventory::RelicQuality::Mythic).spawn;
    for (const auto quality : qualities) {
        for (int tier = 0; tier <= content::MaxLootTier; ++tier) CHECK(mythic.weightAt(tier) <= of(quality).spawn.weightAt(tier));
    }
    CHECK(mythic.weightAt(0) == 0.f && mythic.weightAt(content::MaxLootTier) > 0.f);

    // what the file says itself goes first
    const auto own = read({{"origin", "holy"}, {"quality", "mythic"}, {"price", 5}, {"spawn", {{"tiers", {0}}}}});
    CHECK(own.price == 5 && own.spawn.weightAt(0) == 1.f && own.spawn.weightAt(6) == 0.f);
    // and it says both
    CHECK_THROWS(read({{"quality", "rare"}}));
    CHECK_THROWS(read({{"origin", "fire"}}));
    CHECK_THROWS(read({{"origin", "mud"}, {"quality", "rare"}}));
    CHECK_THROWS(read({{"origin", "fire"}, {"quality", "shiny"}}));
}

TEST(ash_lung_burns_those_near_an_enemy_it_kills) {
    Relics relics;
    relics.take("ash_lung");
    const auto victim = relics.enemyAt(0.f), near = relics.enemyAt(100.f), distant = relics.enemyAt(200.f);
    ship::runTraits(relics.world, relics.ship, &ship::Trait::onKill, victim);
    CHECK(relics.health(near).current == 24.f && relics.health(distant).current == 30.f && relics.health(victim).current == 30.f);
    relics.traits(relics.ship).items[0]->strength = 1.5f;
    ship::runTraits(relics.world, relics.ship, &ship::Trait::onKill, victim);
    CHECK(relics.health(near).current == 15.f);
}

TEST(a_linked_relics_card_shows_how_strong_it_is) {
    Relics relics;
    CHECK(relics.card("coolant_loop", 1.5f) == "HULL -10%, FIRE RATE +22.5%!, Linked +50%!");
    CHECK(relics.card("phase_shell", 1.5f) == "Ability Phase Shell, Lasts 2.25 s!, Cooldown 20 s, Linked +50%!");
    const auto says = [&](const float strength) {
        const auto* heart = relics.catalog.find(ItemKind::Relic, "salvage_heart");
        return heart ? items::ItemType<inventory::Relic>::describe(*heart->as<inventory::Relic>(), strength).description : std::string();
    };
    CHECK(says(1.f) == "Every 10th kill repairs the hull by 5.");
    CHECK(says(1.5f) == "Every 10th kill repairs the hull by 7.5.");
}

TEST(every_shipped_relic_has_an_icon_and_says_something) {
    Relics relics;
    CHECK(relics.catalog.getPlayerItems(ItemKind::Relic).size() >= 10);
    for (const auto& id : relics.catalog.getPlayerItems(ItemKind::Relic)) {
        const auto* relic = relics.catalog.find(ItemKind::Relic, id);
        const auto info = relic ? items::describe(*relic) : inventory::ItemInfo{};
        if (!info.icon || info.description.empty() || info.description.contains('{')) std::printf("  %s\n", id.c_str());
        CHECK(info.icon && !info.description.empty() && !info.description.contains('{'));
        // what it does is on its card, as a number or in words
        CHECK(!info.stats.empty() || info.description.size() > 20);
    }
}

TEST(the_ship_takes_each_relic_once_and_keeps_it) {
    Relics relics;
    for (const char* id : {"phase_shell", "coolant_loop", "salvage_heart"}) relics.take(id);
    CHECK(relics.traits(relics.ship).items.size() == 3 && relics.traits(relics.ship).items[0]->id == "relic:phase_shell");
    const auto* again = relics.catalog.find(ItemKind::Relic, "coolant_loop");
    CHECK(again && !relics.inventory.takesAnother(ItemKind::Relic, "coolant_loop"));
    const auto refusal = again ? relics.inventory.whyNot(*again) : std::nullopt;
    CHECK(refusal && !refusal->message.empty());
}

TEST(a_relic_that_does_nothing_is_refused) {
    Relics relics;
    const content::DefinitionLoader loader{relics.scripts, relics.assets};
    const boost::json::object stone{{"id", "stone"}, {"name", "A stone"}, {"origin", "machine"}, {"quality", "common"}};
    CHECK_THROWS(loader.loadItem(relics.catalog, ItemKind::Relic, engine::files::json::Reader(stone, "stone.json")));
    // and one whose description has something in {} that is no number
    auto typo = stone;
    typo["stats"] = {{"hull", 1.1}};
    for (const char* wrong : {"by {five}", "by {5", "by {}", "by {5 }"}) {
        typo["description"] = wrong;
        CHECK_THROWS(loader.loadItem(relics.catalog, ItemKind::Relic, engine::files::json::Reader(typo, "typo.json")));
    }
}

TEST(cinder_seed_grows_with_every_kill_and_stays_grown) {
    Relics relics;
    CHECK(relics.card("cinder_seed") == "DAMAGE +5%");
    relics.take("cinder_seed");
    const auto damage = [&] { return ship::statsOf(relics.ecs, relics.ship).damage; };
    CHECK(damage() == 1.05f);
    relics.kill(10);
    CHECK(std::abs(damage() - 1.06f) < 1e-4f);
    CHECK(relics.card("cinder_seed", 1.f, relics.traits(relics.ship).items[0]->growth) == "DAMAGE +6%!");
    // linked, half as much again of all of it
    relics.traits(relics.ship).items[0]->strength = 1.5f;
    ship::applyTraits(relics.ecs, relics.ship);
    CHECK(std::abs(damage() - 1.09f) < 1e-4f);
    relics.traits(relics.ship).items[0]->strength = 1.f;

    // and after a run is carried on
    const auto saved = engine::saves::saveComponents(relics.ecs, relics.ship);
    relics.ship = relics.makeShip();
    relics.ecs.addComponent<engine::ecs::Transform>(relics.ship);
    relics.wear(relics.ship);
    engine::saves::loadComponents(relics.ecs, relics.ship, saved);
    ship::applyTraits(relics.ecs, relics.ship);
    CHECK(std::abs(damage() - 1.06f) < 1e-4f);
    // up to what its description says
    relics.kill(1000);
    CHECK(std::abs(damage() - 1.45f) < 1e-4f);
}

TEST(kindling_jar_lights_what_every_fifth_shot_hits) {
    Relics relics;
    relics.take("kindling_jar");
    const auto enemy = relics.enemyAt(0.f), other = relics.enemyAt(10.f);
    const auto isBurning = [&](const engine::ecs::Entity entity) { return relics.ecs.hasComponent<combat::Burning>(entity); };
    for (int hit = 0; hit < 4; ++hit) relics.tellOfHit(enemy, relics.ship, true);
    // what isn't one of the ship's shots doesn't count
    relics.tellOfHit(enemy, relics.ship, false);
    relics.tellOfHit(relics.ship, enemy, true);
    CHECK(!isBurning(enemy));
    relics.tellOfHit(other, relics.ship, true);
    CHECK(isBurning(other) && !isBurning(enemy));
    (void)relics.goOn(4.f);
    CHECK(std::abs(relics.hullOf(other) - 18.f) < 1e-3f && !isBurning(other)); // 4 a second for 3 s
}

TEST(scorched_mirror_burns_those_near_when_the_ship_is_hit) {
    Relics relics;
    relics.take("scorched_mirror");
    const auto near = relics.enemyAt(200.f, 100.f), distant = relics.enemyAt(400.f, 100.f);
    relics.tellOfHit(near, relics.ship, true);
    CHECK(!relics.ecs.hasComponent<combat::Burning>(near));
    relics.tellOfHit(relics.ship, near, true);
    CHECK(relics.ecs.hasComponent<combat::Burning>(near) && !relics.ecs.hasComponent<combat::Burning>(distant));
    (void)relics.goOn(4.f);
    CHECK(std::abs(relics.hullOf(near) - 76.f) < 1e-3f && relics.hullOf(distant) == 100.f);
}

TEST(brine_nozzle_slows_what_the_ships_shots_hit) {
    Relics relics;
    relics.take("brine_nozzle");
    const auto enemy = relics.enemyAt(0.f), other = relics.enemyAt(10.f);
    relics.tellOfHit(other, relics.ship, false); // by a blast, a fire...
    relics.tellOfHit(relics.ship, enemy, true);
    CHECK(relics.slowOf(other) == 0.f && relics.slowOf(relics.ship) == 0.f);
    relics.tellOfHit(enemy, relics.ship, true);
    CHECK(std::abs(relics.slowOf(enemy) - 0.2f) < 1e-5f);
    (void)relics.goOn(2.2f);
    CHECK(relics.slowOf(enemy) == 0.f);
}

TEST(ice_pick_hurts_what_is_slowed_more) {
    Relics relics;
    relics.take("ice_pick");
    const auto cold = relics.enemyAt(0.f, 100.f), warm = relics.enemyAt(10.f, 100.f);
    CHECK(combat::slowDown(relics.ecs, cold, 0.1f, 5.f));
    for (const auto enemy : {cold, warm}) CHECK(combat::dealDamage(relics.world, enemy, {.amount = 20.f, .source = relics.ship}));
    CHECK(relics.hullOf(cold) == 75.f && relics.hullOf(warm) == 80.f);
    // only the ship's
    CHECK(combat::dealDamage(relics.world, cold, {.amount = 20.f, .source = warm}) && relics.hullOf(cold) == 55.f);
}

TEST(permafrost_heart_freezes_those_near_once_a_wave) {
    Relics relics;
    relics.take("permafrost_heart");
    const auto near = relics.enemyAt(300.f), distant = relics.enemyAt(500.f);
    const auto theirs = relics.shotAt(100.f, near), ours = relics.shotAt(100.f, relics.ship);
    const auto lowHull = [&](const engine::ecs::Entity whose) {
        const combat::LowHealth event{.entity = whose};
        ship::tellTraits(relics.world, relics.ship, engine::eventType<combat::LowHealth>(), &event);
    };
    lowHull(near); // an enemy's
    CHECK(relics.slowOf(near) == 0.f);
    lowHull(relics.ship);
    CHECK(relics.slowOf(near) == 1.f && relics.slowOf(theirs) == 1.f && relics.slowOf(distant) == 0.f && relics.slowOf(ours) == 0.f);
    (void)relics.goOn(2.7f);
    CHECK(relics.slowOf(near) == 0.f);
    lowHull(relics.ship);
    CHECK(relics.slowOf(near) == 0.f);
    ship::runTraits(relics.world, relics.ship, &ship::Trait::onWaveStarted, engine::ecs::NullEntity, 2);
    lowHull(relics.ship);
    CHECK(relics.slowOf(near) == 1.f);
}

TEST(kite_key_makes_speed_into_damage) {
    Relics relics;
    relics.take("kite_key");
    auto& body = relics.ecs.addComponent<engine::physics::Rigidbody>(relics.ship);
    const auto enemy = relics.enemyAt(0.f, 100.f);
    const auto hit = [&](const float speed) {
        relics.ecs.getComponent<engine::physics::Rigidbody>(relics.ship).velocity = {0.f, speed};
        const float before = relics.hullOf(enemy);
        CHECK(combat::dealDamage(relics.world, enemy, {.amount = 10.f, .source = relics.ship}));
        return before - relics.hullOf(enemy);
    };
    body.velocity = {};
    CHECK(hit(0.f) == 10.f);
    CHECK(std::abs(hit(100.f) - 11.f) < 1e-3f && std::abs(hit(200.f) - 12.f) < 1e-3f); // its top speed is 200
    CHECK(std::abs(hit(900.f) - 12.f) < 1e-3f); // thrown faster than it can fly
}

TEST(storm_drum_speeds_up_the_start_of_every_wave) {
    Relics relics;
    relics.ecs.addComponent<pilots::PilotStats>(relics.ship);
    relics.take("storm_drum");
    const auto rate = [&] { return ship::statsOf(relics.ecs, relics.ship).fireRate; };
    const auto wave = [&](const int number) {
        ship::runTraits(relics.world, relics.ship, &ship::Trait::onWaveStarted, engine::ecs::NullEntity, number);
    };
    CHECK(rate() == 1.f);
    wave(1);
    CHECK(std::abs(rate() - 1.4f) < 1e-5f);
    (void)relics.goOn(6.f);
    wave(2); // it starts over, and doesn't add up
    CHECK(std::abs(rate() - 1.4f) < 1e-5f);
    (void)relics.goOn(8.f);
    CHECK(std::abs(rate() - 1.4f) < 1e-5f);

    // saved in the middle of it and carried on, it ends as it would have
    const auto saved = engine::saves::saveComponents(relics.ecs, relics.ship);
    relics.ship = relics.makeShip();
    relics.ecs.addComponent<engine::ecs::Transform>(relics.ship);
    relics.ecs.addComponent<pilots::PilotStats>(relics.ship);
    relics.wear(relics.ship);
    engine::saves::loadComponents(relics.ecs, relics.ship, saved);
    CHECK(std::abs(rate() - 1.4f) < 1e-5f);
    (void)relics.goOn(2.3f);
    CHECK(std::abs(rate() - 1.f) < 1e-5f);
}

TEST(spite_coil_gives_half_of_a_hit_back) {
    Relics relics;
    relics.take("spite_coil");
    const auto enemy = relics.enemyAt(50.f, 100.f);
    CHECK(combat::dealDamage(relics.world, relics.ship, {.amount = 20.f, .source = enemy}));
    CHECK(relics.health(relics.ship).current == 80.f && relics.hullOf(enemy) == 90.f);
    // nobody's, or its own
    CHECK(combat::dealDamage(relics.world, relics.ship, {.amount = 20.f}) && combat::dealDamage(relics.world, relics.ship, {.amount = 20.f, .source = relics.ship}));
    CHECK(relics.health(relics.ship).current == 40.f);
}

TEST(thunderhead_strikes_everyone_on_screen_every_fifteenth_kill) {
    Relics relics;
    relics.take("thunderhead");
    const auto near = relics.enemyAt(300.f, 100.f), other = relics.enemyAt(-900.f, 100.f), away = relics.enemyAt(1500.f, 100.f);
    relics.kill(14);
    CHECK(relics.hullOf(near) == 100.f);
    relics.kill(1);
    CHECK(relics.hullOf(near) == 85.f && relics.hullOf(other) == 85.f && relics.hullOf(away) == 100.f);
    relics.kill(15);
    CHECK(relics.hullOf(near) == 70.f);
}

TEST(morning_bell_repairs_at_the_start_of_every_wave) {
    Relics relics;
    relics.take("morning_bell");
    relics.health(relics.ship).current = 50.f;
    ship::runTraits(relics.world, relics.ship, &ship::Trait::onWaveStarted, engine::ecs::NullEntity, 1);
    CHECK(relics.health(relics.ship).current == 58.f);
}

TEST(unbroken_seal_hurts_more_while_the_hull_is_whole) {
    Relics relics;
    relics.take("unbroken_seal");
    const auto enemy = relics.enemyAt(0.f, 100.f);
    const auto hit = [&](const float hull) {
        relics.health(relics.ship).current = hull;
        const float before = relics.hullOf(enemy);
        CHECK(combat::dealDamage(relics.world, enemy, {.amount = 10.f, .source = relics.ship}));
        return before - relics.hullOf(enemy);
    };
    CHECK(std::abs(hit(100.f) - 12.f) < 1e-3f && std::abs(hit(90.f) - 12.f) < 1e-3f && hit(89.f) == 10.f);
}

TEST(guardian_feather_keeps_the_ship_safe_for_longer_after_a_hit) {
    Relics relics;
    relics.take("guardian_feather");
    const auto enemy = relics.enemyAt(0.f);
    relics.health(relics.ship).invulnerableFor = 0.75f;
    relics.tellOfHit(enemy, relics.ship, true);
    CHECK(relics.health(relics.ship).invulnerableFor == 0.75f);
    relics.tellOfHit(relics.ship, enemy, true);
    CHECK(relics.health(relics.ship).invulnerableFor == 1.25f);
}

TEST(alms_bowl_repairs_for_every_ten_scrap) {
    Relics relics;
    relics.take("alms_bowl");
    relics.health(relics.ship).current = 50.f;
    const auto pickUp = [&](const int amount) {
        const inventory::ScrapPickedUp event{.entity = relics.ship, .amount = amount};
        ship::tellTraits(relics.world, relics.ship, engine::eventType<inventory::ScrapPickedUp>(), &event);
        return relics.health(relics.ship).current;
    };
    CHECK(pickUp(7) == 50.f && pickUp(7) == 52.f && pickUp(5) == 52.f && pickUp(1) == 54.f && pickUp(35) == 60.f);
}

TEST(dawn_lantern_hits_those_near_for_what_the_hull_gains) {
    Relics relics;
    relics.take("dawn_lantern");
    const auto near = relics.enemyAt(200.f, 100.f), distant = relics.enemyAt(400.f, 100.f);
    auto& health = relics.health(relics.ship);
    health.current = 50.f;
    (void)relics.goOn(0.2f);
    CHECK(relics.hullOf(near) == 100.f); // it was damaged, not repaired
    relics.health(relics.ship).heal(10.f);
    (void)relics.goOn(0.2f);
    CHECK(relics.hullOf(near) == 70.f && relics.hullOf(distant) == 100.f);
    // little by little counts too, once there is enough of it
    for (int time = 0; time < 3; ++time) {
        relics.health(relics.ship).heal(1.f);
        (void)relics.goOn(0.2f);
    }
    CHECK(relics.hullOf(near) == 64.f);
    // only what the hull really gains, and not a hull that got bigger
    relics.health(relics.ship).current = 99.f;
    (void)relics.goOn(0.2f);
    const float before = relics.hullOf(near);
    relics.take("halo_plate");
    (void)relics.goOn(0.2f);
    CHECK(relics.health(relics.ship).max > 100.f && relics.hullOf(near) == before);
}

TEST(a_number_in_a_description_can_get_smaller) {
    CHECK(inventory::textAt("back {/20} seconds after", 1.f) == "back 20 seconds after");
    CHECK(inventory::textAt("repairs {5} every {/30} s", 1.5f) == "repairs 7.5 every 20 s");
    CHECK(!inventory::textAt("{/}", 1.f) && !inventory::textAt("{/x}", 1.f));
}

TEST(hollow_moon_lets_some_hits_through) {
    Relics relics;
    relics.take("hollow_moon");
    int through = 0;
    const auto hit = [&](const combat::DamageType type) {
        auto& health = relics.health(relics.ship);
        health.current = 100.f;
        health.invulnerableFor = 0.f;
        return !combat::dealDamage(relics.world, relics.ship, {.amount = 10.f, .type = type});
    };
    for (int time = 0; time < 2000; ++time) through += hit(combat::DamageType::Projectile);
    CHECK(through > 220 && through < 380); // 300 of them, give or take
    for (int time = 0; time < 200; ++time) CHECK(!hit(combat::DamageType::Gravity));
}

TEST(far_compass_hurts_more_far_from_the_start) {
    Relics relics;
    relics.take("far_compass");
    const auto enemy = relics.enemyAt(0.f, 1000.f);
    const auto hit = [&](const float chunks) {
        relics.ecs.getComponent<engine::ecs::Transform>(relics.ship).setPosition({chunks * 1024.f + 10.f, 0.f});
        const float before = relics.hullOf(enemy);
        CHECK(combat::dealDamage(relics.world, enemy, {.amount = 100.f, .source = relics.ship}));
        return before - relics.hullOf(enemy);
    };
    CHECK(std::abs(hit(0.f) - 100.f) < 0.01f && std::abs(hit(8.f) - 112.5f) < 0.01f && std::abs(hit(16.f) - 125.f) < 0.01f && std::abs(hit(90.f) - 125.f) < 0.01f);
}

TEST(slow_star_slows_everyone_when_an_ability_is_used) {
    Relics relics;
    relics.take("slow_star");
    const auto enemy = relics.enemyAt(500.f), away = relics.enemyAt(2000.f);
    const ship::AbilityUsed event{.entity = relics.ship, .ability = engine::core::Name("Blink")};
    ship::tellTraits(relics.world, relics.ship, engine::eventType<ship::AbilityUsed>(), &event);
    CHECK(relics.slowOf(enemy) == 0.5f && relics.slowOf(away) == 0.f);
    (void)relics.goOn(3.2f);
    CHECK(relics.slowOf(enemy) == 0.f);
}

TEST(trade_chip_makes_the_shop_cheaper) {
    Relics relics;
    CHECK(relics.card("trade_chip") == "BARGAIN +10%");
    relics.take("trade_chip");
    run::Shop shop;
    shop.setBargain(ship::statsOf(relics.ecs, relics.ship).bargain);
    CHECK(shop.asking(120) == 108 && shop.asking(run::Shop::RepairPrice) == 18);
}

TEST(mine_layer_drops_a_mine_every_few_seconds_of_a_fight) {
    Relics relics;
    relics.take("mine_layer");
    (void)relics.goOn(20.f);
    CHECK(relics.casts().empty()); // no fight
    (void)relics.enemyAt(500.f, 100.f);
    (void)relics.goOn(0.2f);
    CHECK(relics.casts() == "drift_mine 28 ");
    (void)relics.goOn(8.2f);
    CHECK(relics.casts() == "drift_mine 28 drift_mine 28 ");
}

TEST(mender_repairs_in_a_fight_and_not_while_waiting) {
    Relics relics;
    relics.take("mender");
    relics.health(relics.ship).current = 50.f;
    (void)relics.goOn(10.f);
    CHECK(relics.health(relics.ship).current == 50.f);
    int drones = 0;
    relics.ecs.view<ship::Drone>().each([&](const engine::ecs::Entity, const ship::Drone&) { ++drones; });
    CHECK(drones == 1); // it is there all the same
    (void)relics.enemyAt(500.f);
    (void)relics.goOn(6.2f);
    CHECK(relics.health(relics.ship).current == 54.f); // at once, and every 2 s
}
