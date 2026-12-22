// Loot tables (run::LootTables): spawn tiers, where a roll's tier comes from, what
// "any" lines pick, chance and rolls, nested tables, what isn't available, the shop's
// picker, and the shipped tables.

#include "TestFramework.h"

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"
#include "engine/Core/Random.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Run/Loot.h"
#include "game/Run/Shop.h"

using namespace ms;
using content::LootEntry;
using content::LootTableDefinition;
using content::SpawnTiers;
using inventory::ItemKind;
using run::LootContext;
using run::LootDrop;
using run::LootTables;

namespace {
    LootEntry anySpell(const float weight = 1.f, std::string type = {}) {
        return {.kind = LootEntry::Kind::Any, .item = ItemKind::Spell, .type = std::move(type), .weight = weight};
    }

    // three spells: "low" at tier 0, "high" (a projectile) and "charm" (a modifier) at tier 3
    LootTables spellTables() {
        LootTables loot;
        loot.addItem({ItemKind::Spell, "low"}, {.tiers = {0}}, "projectile");
        loot.addItem({ItemKind::Spell, "high"}, {.tiers = {3}}, "projectile");
        loot.addItem({ItemKind::Spell, "charm"}, {.tiers = {3}, .weights = {2.f}}, "modifier");
        loot.addTable({.id = "any", .entries = {anySpell()}});
        loot.addTable({.id = "charms", .entries = {anySpell(1.f, "modifier")}});
        return loot;
    }

    // what `count` rolls of the table give, by id
    std::multiset<std::string> rollMany(const LootTables& loot, const std::string& table, const LootContext& context,
                                        const int count = 300) {
        engine::core::Random random(42);
        std::multiset<std::string> seen;
        for (int i = 0; i < count; ++i) {
            for (const auto& drop : loot.roll(table, context, random)) seen.insert(drop.item ? drop.item->id : "scrap");
        }
        return seen;
    }

    // the wave whose tier is `tier`
    int waveAtTier(const int tier) { return tier * run::WavesPerLootTier + 1; }
}

TEST(spawn_tiers_weigh_each_tier) {
    const SpawnTiers some{.tiers = {1, 2}, .weights = {1.f, 0.5f}};
    CHECK(some.weightAt(0) == 0.f && some.weightAt(1) == 1.f && some.weightAt(2) == 0.5f);
    CHECK(SpawnTiers{}.weightAt(5) == 1.f); // without "spawn": every tier
    CHECK(SpawnTiers{.never = true}.weightAt(0) == 0.f);
    CHECK(SpawnTiers{.tiers = {4}}.weightAt(4) == 1.f); // no weights: 1 each
}

TEST(loot_tiers_grow_with_waves_and_distance) {
    CHECK(run::lootTierOfWave(1) == 0 && run::lootTierOfWave(2) == 0);
    CHECK(run::lootTierOfWave(3) == 1);
    CHECK(run::lootTierOfWave(500) == content::MaxLootTier);
    CHECK(run::lootTierOfDistance(0) == 0 && run::lootTierOfDistance(3) == 1);
    CHECK(run::lootTierOfDistance(99) == content::MaxLootTier);

    LootTables loot;
    const LootContext waveFive{.wave = 5, .distance = 8};
    const LootContext rockFarOut{.wave = 5, .distance = 8, .inSpace = true};
    CHECK(loot.tierOf({.id = "t"}, waveFive) == 2);   // source: the wave
    CHECK(loot.tierOf({.id = "t"}, rockFarOut) == 4); // source: the distance
    CHECK(loot.tierOf({.id = "t", .tier = content::LootTier::Highest}, waveFive) == 4);
    CHECK(loot.tierOf({.id = "t", .tier = content::LootTier::Fixed, .fixedTier = 1, .tierOffset = 2}, waveFive) == 3);
    CHECK(loot.tierOf({.id = "t", .tierOffset = 9}, waveFive) == content::MaxLootTier);
    CHECK(loot.tierOf({.id = "t"}, {.wave = 5, .tier = 6}) == 6); // a script's tier wins
}

TEST(any_spell_picks_what_turns_up_at_the_tier) {
    const auto loot = spellTables();
    const auto early = rollMany(loot, "any", {.wave = 1});
    CHECK(early.count("low") == 300);
    const auto later = rollMany(loot, "any", {.wave = waveAtTier(3)});
    CHECK(later.count("low") == 0);
    CHECK(later.count("high") > 50 && later.count("charm") > later.count("high")); // charm weighs 2 there
    CHECK(rollMany(loot, "charms", {.wave = waveAtTier(3)}).count("charm") == 300);
    // nothing at tier 5: the nearest tier below with something
    const auto past = rollMany(loot, "any", {.wave = waveAtTier(5)});
    CHECK(past.count("low") == 0 && past.count("high") + past.count("charm") == 300);
    // nothing modifier-like at tier 0: the nearest tier above
    CHECK(rollMany(loot, "charms", {.wave = 1}).count("charm") == 300);
}

TEST(what_isnt_available_never_drops) {
    auto loot = spellTables();
    loot.addItem({ItemKind::Turret, "cannon"}, {});
    loot.addTable({.id = "mixed",
                   .entries = {{.kind = LootEntry::Kind::Item, .item = ItemKind::Turret, .id = "cannon", .weight = 100.f},
                               {.kind = LootEntry::Kind::Scrap, .scrapLeast = 5, .scrapMost = 5}}});
    const inventory::ItemFilter noHigh = [](const ItemKind kind, const std::string_view id) {
        return kind == ItemKind::Spell ? id != "high" : false; // no turrets at all, and no "high"
    };
    const LootContext context{.wave = waveAtTier(3), .available = &noHigh};
    const auto picked = rollMany(loot, "any", context);
    CHECK(picked.count("high") == 0 && picked.count("charm") == 300);
    // a line that could only give what is locked isn't picked: the scrap is, every time
    CHECK(rollMany(loot, "mixed", context, 50).count("scrap") == 50);
}

TEST(chance_rolls_scrap_and_nested_tables) {
    auto loot = spellTables();
    loot.addTable({.id = "never", .chance = 0.f, .entries = {anySpell()}});
    loot.addTable({.id = "three", .rolls = 3, .entries = {anySpell()}});
    loot.addTable({.id = "scrap", .entries = {{.kind = LootEntry::Kind::Scrap, .scrapLeast = 4, .scrapMost = 6}}});
    loot.addTable({.id = "outer", .entries = {{.kind = LootEntry::Kind::Table, .id = "scrap"}}});
    loot.addTable({.id = "loop_a", .entries = {{.kind = LootEntry::Kind::Table, .id = "loop_b"}}});
    loot.addTable({.id = "loop_b", .entries = {{.kind = LootEntry::Kind::Table, .id = "loop_a"}}});
    engine::core::Random random(7);
    CHECK(loot.roll("never", {}, random).empty());
    CHECK(loot.roll("never", {}, random, 1.f).size() == 1); // an enemy's drop_chance in its place
    CHECK(loot.roll("any", {}, random, 0.f).empty());
    CHECK(loot.roll("three", {}, random).size() == 3);
    for (int i = 0; i < 50; ++i) {
        const auto drops = loot.roll("outer", {}, random);
        CHECK(drops.size() == 1 && !drops[0].item && drops[0].scrap >= 4 && drops[0].scrap <= 6);
    }
    CHECK(loot.roll("loop_a", {}, random).empty()); // cut off, not stuck
    CHECK(loot.roll("missing", {}, random).empty());
}

TEST(an_old_loot_list_drops_spells_and_turrets_by_id) {
    auto loot = spellTables();
    loot.addItem({ItemKind::Turret, "cannon"}, {.never = true}); // never picked by "any", but named here
    loot.addTable({.id = "enemy:x",
                   .entries = {{.kind = LootEntry::Kind::ItemId, .id = "cannon"}, {.kind = LootEntry::Kind::ItemId, .id = "low"}}});
    const auto seen = rollMany(loot, "enemy:x", {.wave = waveAtTier(6)});
    CHECK(seen.count("cannon") > 100 && seen.count("low") > 100); // fixed ids ignore the tier
}

TEST(the_shop_offers_what_its_picker_chooses) {
    run::Shop shop;
    shop.setCatalog({{ItemKind::Spell, "a", "A", 10}, {ItemKind::Spell, "b", "B", 10},
                     {ItemKind::Turret, "t", "T", 50}, {ItemKind::Spell, "c", "C", 10}});
    shop.setPicker([](std::size_t) {
        return std::vector<inventory::ItemRef>{
            {ItemKind::Turret, "t"}, {ItemKind::Spell, "unknown"}, {ItemKind::Turret, "t"}, {ItemKind::Spell, "b"}};
    });
    engine::core::Random random(3);
    shop.open(random.engine());
    const auto& offers = shop.getOffers();
    CHECK(offers.size() == 2); // what it doesn't sell, and the repeat, are left out
    CHECK(offers[0].item.id == "t" && offers[1].item.id == "b");

    // a picker that finds nothing: picked evenly instead
    shop.setPicker([](std::size_t) { return std::vector<inventory::ItemRef>{}; });
    shop.open(random.engine());
    CHECK(shop.getOffers().size() == run::Shop::OfferCount);
}

TEST(a_weighted_pick_follows_the_weights) {
    const std::vector<float> weights{0.f, 1.f, 3.f, -2.f, 0.f};
    const auto itself = [](const float weight) { return weight; };
    engine::core::Random random(7);
    int second = 0, third = 0;
    for (int i = 0; i < 4000; ++i) {
        const auto* picked = random.pickWeighted(weights, itself);
        second += picked == &weights[1];
        third += picked == &weights[2];
    }
    CHECK(second + third == 4000); // never one without a weight
    CHECK(third > 2 * second && third < 4 * second);

    // one draw a pick, and none when there is nothing to pick
    engine::core::Random picks(9), draws(9);
    (void)picks.pickWeighted(weights, itself);
    (void)draws.uniform();
    const std::vector<float> nothing{0.f, 0.f};
    CHECK(picks.pickWeighted(nothing, itself) == nullptr);
    CHECK(picks.uniform() == draws.uniform());
}

TEST(shipped_loot_tables_name_what_exists) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    engine::assets::AssetManager assets;
    const content::DefinitionLoader loader{scripts, assets};
    // the ids straight from the files: without sprites loaded, the loader would skip the
    // items that name an icon
    const auto playerIds = [](const std::string& folder) {
        std::set<std::string> ids;
        for (const auto& file : std::filesystem::directory_iterator(engine::files::dataPath("assets/entities/" + folder))) {
            const auto object = engine::files::json::readObjectFile(file.path(), "definition");
            const engine::files::json::Reader reader(object, file.path().string());
            if (!reader.get("enemy_only", false)) ids.insert(reader.required<std::string>("id"));
        }
        return ids;
    };
    inventory::PerItemKind<std::set<std::string>> items;
    for (const auto kind : inventory::AllItemKinds) items[kind] = playerIds(inventory::pluralOf(kind));
    std::set<std::string> tables;
    const auto loaded = loader.loadLootTables();
    for (const auto& table : loaded) tables.insert(table.id);
    CHECK(tables.contains("shop"));
    for (const auto& table : loaded) {
        for (const auto& entry : table.entries) {
            switch (entry.kind) {
                case LootEntry::Kind::Item: CHECK(items[entry.item].contains(entry.id)); break;
                case LootEntry::Kind::Table: CHECK(tables.contains(entry.id)); break;
                default: break;
            }
        }
    }
    for (const auto& enemy : loader.loadEnemies()) {
        if (!enemy.lootTable.empty()) CHECK(tables.contains(enemy.lootTable));
        for (const auto& id : enemy.loot) CHECK(std::ranges::any_of(inventory::AllItemKinds, [&](const ItemKind kind) { return items[kind].contains(id); }));
    }
}
