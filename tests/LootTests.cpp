// Loot tables (scene_logic::LootTables): spawn tiers, where a roll's tier comes from, what
// "any" lines pick, chance and rolls, nested tables, what isn't available, the shop's
// picker, and the shipped tables.

#include "TestFramework.h"

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Random.h"
#include "game/Content/DefinitionLoader.h"
#include "game/SceneLogic/Loot.h"
#include "game/SceneLogic/Shop.h"

using namespace ms;
using content::LootEntry;
using content::LootTableDefinition;
using content::SpawnTiers;
using scene_logic::LootContext;
using scene_logic::LootDrop;
using scene_logic::LootTables;

namespace {
    LootEntry anySpell(const float weight = 1.f, std::string type = {}) {
        return {.kind = LootEntry::Kind::AnySpell, .id = std::move(type), .weight = weight};
    }

    // three spells: "low" at tier 0, "high" (a projectile) and "charm" (a modifier) at tier 3
    LootTables spellTables() {
        LootTables loot;
        loot.addSpell("low", "projectile", {.tiers = {0}});
        loot.addSpell("high", "projectile", {.tiers = {3}});
        loot.addSpell("charm", "modifier", {.tiers = {3}, .weights = {2.f}});
        loot.addTable({.id = "any", .entries = {anySpell()}});
        loot.addTable({.id = "charms", .entries = {anySpell(1.f, "modifier")}});
        return loot;
    }

    // what `count` rolls of the table give, by id
    std::multiset<std::string> rollMany(const LootTables& loot, const std::string& table, const LootContext& context,
                                        const int count = 300) {
        engine::utility::Random random(42);
        std::multiset<std::string> seen;
        for (int i = 0; i < count; ++i) {
            for (const auto& drop : loot.roll(table, context, random)) seen.insert(drop.id.empty() ? "scrap" : drop.id);
        }
        return seen;
    }

    // the wave whose tier is `tier`
    int waveAtTier(const int tier) { return tier * scene_logic::WavesPerLootTier + 1; }
}

TEST(spawn_tiers_weigh_each_tier) {
    const SpawnTiers some{.tiers = {1, 2}, .weights = {1.f, 0.5f}};
    CHECK(some.weightAt(0) == 0.f && some.weightAt(1) == 1.f && some.weightAt(2) == 0.5f);
    CHECK(SpawnTiers{}.weightAt(5) == 1.f); // without "spawn": every tier
    CHECK(SpawnTiers{.never = true}.weightAt(0) == 0.f);
    CHECK(SpawnTiers{.tiers = {4}}.weightAt(4) == 1.f); // no weights: 1 each
}

TEST(loot_tiers_grow_with_waves_and_distance) {
    CHECK(scene_logic::lootTierOfWave(1) == 0 && scene_logic::lootTierOfWave(2) == 0);
    CHECK(scene_logic::lootTierOfWave(3) == 1);
    CHECK(scene_logic::lootTierOfWave(500) == content::MaxLootTier);
    CHECK(scene_logic::lootTierOfDistance(0) == 0 && scene_logic::lootTierOfDistance(3) == 1);
    CHECK(scene_logic::lootTierOfDistance(99) == content::MaxLootTier);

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
    loot.addTurret("cannon", {});
    loot.addTable({.id = "mixed",
                   .entries = {{.kind = LootEntry::Kind::Turret, .id = "cannon", .weight = 100.f},
                               {.kind = LootEntry::Kind::Scrap, .scrapLeast = 5, .scrapMost = 5}}});
    const scene_logic::LootAvailability noHigh = [](const LootDrop::Kind kind, const std::string_view id) {
        return kind == LootDrop::Kind::Spell ? id != "high" : false; // no turrets at all, and no "high"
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
    engine::utility::Random random(7);
    CHECK(loot.roll("never", {}, random).empty());
    CHECK(loot.roll("never", {}, random, 1.f).size() == 1); // an enemy's drop_chance in its place
    CHECK(loot.roll("any", {}, random, 0.f).empty());
    CHECK(loot.roll("three", {}, random).size() == 3);
    for (int i = 0; i < 50; ++i) {
        const auto drops = loot.roll("outer", {}, random);
        CHECK(drops.size() == 1 && drops[0].kind == LootDrop::Kind::Scrap && drops[0].amount >= 4 && drops[0].amount <= 6);
    }
    CHECK(loot.roll("loop_a", {}, random).empty()); // cut off, not stuck
    CHECK(loot.roll("missing", {}, random).empty());
}

TEST(an_old_loot_list_drops_spells_and_turrets_by_id) {
    auto loot = spellTables();
    loot.addTurret("cannon", {.never = true}); // never picked by "any", but named here
    loot.addTable({.id = "enemy:x",
                   .entries = {{.kind = LootEntry::Kind::Item, .id = "cannon"}, {.kind = LootEntry::Kind::Item, .id = "low"}}});
    const auto seen = rollMany(loot, "enemy:x", {.wave = waveAtTier(6)});
    CHECK(seen.count("cannon") > 100 && seen.count("low") > 100); // fixed ids ignore the tier
}

TEST(the_shop_offers_what_its_picker_chooses) {
    using scene_logic::ShopItemKind;
    scene_logic::Shop shop;
    shop.setCatalog({{ShopItemKind::Spell, "a", "A", 10}, {ShopItemKind::Spell, "b", "B", 10},
                     {ShopItemKind::Turret, "t", "T", 50}, {ShopItemKind::Spell, "c", "C", 10}});
    shop.setPicker([](std::size_t) {
        return std::vector<std::pair<ShopItemKind, std::string>>{
            {ShopItemKind::Turret, "t"}, {ShopItemKind::Spell, "unknown"}, {ShopItemKind::Turret, "t"}, {ShopItemKind::Spell, "b"}};
    });
    engine::utility::Random random(3);
    shop.open(random.engine());
    const auto& offers = shop.getOffers();
    CHECK(offers.size() == 2); // what it doesn't sell, and the repeat, are left out
    CHECK(offers[0].item.id == "t" && offers[1].item.id == "b");

    // a picker that finds nothing: picked evenly instead
    shop.setPicker([](std::size_t) { return std::vector<std::pair<ShopItemKind, std::string>>{}; });
    shop.open(random.engine());
    CHECK(shop.getOffers().size() == scene_logic::Shop::OfferCount);
}

TEST(shipped_loot_tables_name_what_exists) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    engine::utility::AssetManager assets;
    const content::DefinitionLoader loader{scripts, assets};
    // the ids straight from the files: without sprites loaded, the loader would skip the
    // spells and turrets that name an icon
    const auto playerIds = [](const std::string& folder) {
        std::set<std::string> ids;
        for (const auto& file : std::filesystem::directory_iterator(engine::utility::dataPath("assets/entities/" + folder))) {
            const auto object = engine::utility::json::readObjectFile(file.path(), "definition");
            const engine::utility::json::Reader reader(object, file.path().string());
            if (!reader.get("enemy_only", false)) ids.insert(reader.required<std::string>("id"));
        }
        return ids;
    };
    const auto spells = playerIds("spells");
    const auto turrets = playerIds("turrets");
    std::set<std::string> tables;
    const auto loaded = loader.loadLootTables();
    for (const auto& table : loaded) tables.insert(table.id);
    CHECK(tables.contains("shop"));
    for (const auto& table : loaded) {
        for (const auto& entry : table.entries) {
            switch (entry.kind) {
                case LootEntry::Kind::Spell: CHECK(spells.contains(entry.id)); break;
                case LootEntry::Kind::Turret: CHECK(turrets.contains(entry.id)); break;
                case LootEntry::Kind::Table: CHECK(tables.contains(entry.id)); break;
                default: break;
            }
        }
    }
    for (const auto& enemy : loader.loadEnemies()) {
        if (!enemy.lootTable.empty()) CHECK(tables.contains(enemy.lootTable));
        for (const auto& id : enemy.loot) CHECK(spells.contains(id) || turrets.contains(id));
    }
}
