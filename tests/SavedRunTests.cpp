// Runs saved by earlier builds, checked in as files (tests/data/runs), must keep loading.
//
// run_v3.json is a run as version 3 of the format writes it (saves::runFormat), with a bit of
// everything whose saved form is written out by hand: spells and turrets in their slots and
// lying in space, the shop's offers, the ship's hull, stats and abilities. Never change it or
// write it again to make a test pass: players have files like it. When the format's version
// goes up, a migration has to bring this one along, and the new version gets a file of its own.
//
// Its ids are smallCatalog's, not the shipped ones, so tuning the game doesn't touch it.

#include "TestFramework.h"

#include <cstdio>
#include <filesystem>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <boost/json.hpp>

#include "engine/ECS/ECS.h"
#include "engine/ECS/Transform.h"
#include "engine/Files/DataPath.h"
#include "engine/Saves/Parts.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Saves/Serialization.h"
#include "game/Combat/Health.h"
#include "game/Content/Catalog.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Inventory/ItemKind.h"
#include "game/Inventory/Pickup.h"
#include "game/Items/ItemTypes.h"
#include "game/Pilots/PilotStats.h"
#include "game/Run/RunStats.h"
#include "game/Run/Shop.h"
#include "game/Run/Waves.h"
#include "game/Saves/HeldItem.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/RunState.h"
#include "game/Saves/Stats.h"
#include "game/Ship/Abilities.h"
#include "game/World/Spawners.h"

using namespace ms;
using inventory::ItemKind;

namespace {
    struct TempFolder {
        std::filesystem::path path;
        TempFolder() {
            std::random_device device;
            path = std::filesystem::temp_directory_path() / ("meteorship-saved-run-test-" + std::to_string(device()));
            std::filesystem::create_directories(path);
        }
        ~TempFolder() {
            std::error_code ignore;
            std::filesystem::remove_all(path, ignore);
        }
        TempFolder(const TempFolder&) = delete;
        TempFolder& operator=(const TempFolder&) = delete;
    };

    inventory::Spell spell(const std::string& name, const std::optional<int> uses = std::nullopt) {
        inventory::Spell made{name, inventory::Projectile{}};
        made.getStats().uses = uses;
        return made;
    }

    // what the saved runs name, but for "retired_spell", which no file defines any more
    content::Catalog smallCatalog() {
        content::Catalog catalog;
        catalog.add(items::SpellDefinition{{.id = "bolt", .price = 25}, "projectile", spell("Bolt")});
        catalog.add(items::SpellDefinition{{.id = "mend", .price = 50}, "utility", spell("Mend", 5)});
        catalog.add(items::TurretDefinition{
            {.id = "gun", .price = 80}, inventory::Turret{"Gun", std::nullopt, {.manaMax = 100.f, .capacity = 3}}, {"bolt"}});
        catalog.add(items::TurretDefinition{
            {.id = "cannon", .price = 90}, inventory::Turret{"Cannon", std::nullopt, {.manaMax = 100.f, .capacity = 2}}, {}});
        return catalog;
    }

    // Whether `written` still says all that `saved` said, the same way. It may say more (a field
    // or a kind of item added since), and leave out what was null. Prints what is different.
    bool saysAll(const boost::json::value& written, const boost::json::value& saved, const std::string& where) {
        const auto differs = [&] {
            std::printf("  %s: %s was saved, %s is written now\n", where.c_str(), boost::json::serialize(saved).c_str(),
                        boost::json::serialize(written).c_str());
            return false;
        };
        if (saved.is_object()) {
            if (!written.is_object()) return differs();
            bool same = true;
            for (const auto& [key, value] : saved.as_object()) {
                const auto* now = written.as_object().if_contains(key);
                if (!now && value.is_null()) continue;
                same = saysAll(now ? *now : boost::json::value(), value, where + "." + std::string(key)) && same;
            }
            return same;
        }
        if (saved.is_array()) {
            if (!written.is_array() || written.as_array().size() != saved.as_array().size()) return differs();
            bool same = true;
            for (std::size_t i = 0; i < saved.as_array().size(); ++i) {
                same = saysAll(written.as_array()[i], saved.as_array()[i], where + "[" + std::to_string(i) + "]") && same;
            }
            return same;
        }
        return written == saved || differs();
    }

    // the checked-in run, read as the game reads one: from a save file's slot
    std::optional<saves::RunSave> readRun(const std::string& name) {
        engine::files::initDataRoot();
        const TempFolder folder;
        saves::Profiles profiles(folder.path / "saves", folder.path / "backups");
        profiles.create(0);
        // a copy, since a file that can't be read is moved into the backups
        std::filesystem::copy_file(engine::files::dataPath("tests/data/runs/" + name), profiles.runFile(0, 1));
        return profiles.loadRun(0, 1);
    }
}

TEST(a_run_saved_as_version_3_still_has_its_state) {
    const auto run = readRun("run_v3.json");
    CHECK(run.has_value());
    if (!run) return;
    CHECK(run->pilot == "rook" && run->seed == 18364758544493064720ULL);
    CHECK(run->origin.x == 1 && run->origin.y == -1);
    CHECK(run->summary.pilotName == "Rook" && run->summary.wave == 4 && run->summary.time == 312.75f);

    // the parts by the names RunSaver::listParts gives them
    const auto catalog = smallCatalog();
    run::RunStats stats;
    int scrap = 0;
    float scrapFraction = 0.f;
    saves::Counters counters;
    run::WaveDirector::Progress waves;
    run::Shop shop;
    shop.setCatalog(catalog.getShopItems());
    bool shopOpen = false;
    int shopWave = 0;
    inventory::Inventory inventory;
    engine::saves::Parts parts;
    parts.add("stats", stats)
        .add("scrap", scrap)
        .add("scrap_fraction", scrapFraction)
        .add("counters", counters)
        .add("waves", waves)
        .add("shop", [&] { return shop.state(); }, [&](const run::Shop::State& saved) { shop.restore(saved); })
        .add("shop_open", shopOpen)
        .add("shop_wave", shopWave)
        .add("inventory", [&] { return saves::saveInventory(inventory); },
             [&](const saves::InventorySave& saved) { saves::loadInventory(catalog, saved, inventory); });
    parts.load(run->parts);

    CHECK(stats.score == 1250 && stats.kills == 31 && stats.timeSurvived == 312.75f);
    CHECK(scrap == 85 && scrapFraction == 0.25f && shopOpen && shopWave == 4);
    CHECK(counters.size() == 4 && saves::counterValue(counters, "kills.scout") == 24);
    CHECK(waves.waveIndex == 4 && waves.wavesStarted == 4 && waves.pauseLeft == 4.f);

    // the offers hold their kind as a number
    CHECK(shop.getOffers().size() == 3 && shop.getRerolls() == 2);
    if (shop.getOffers().size() == 3) {
        CHECK(shop.getOffers()[0].item.kind == ItemKind::Spell && shop.getOffers()[0].sold);
        CHECK(shop.getOffers()[1].item.kind == ItemKind::Turret && shop.getOffers()[1].item.id == "cannon");
        CHECK(!shop.getOffers()[1].sold && shop.getOffers()[2].item.id == "bolt");
    }

    // every item in the slot it was in, as used as it was
    const auto& spells = inventory.slots<inventory::Spell>();
    CHECK(spells.size() == 12 && inventory.slotCount(ItemKind::Turret) == 4);
    CHECK(spells[0] && spells[0]->getId() == "bolt" && !spells[0]->getStats().uses);
    CHECK(!spells[1] && spells[2] && spells[2]->getId() == "mend" && spells[2]->getStats().uses == 3);
    const auto* gun = inventory.turretAt(0);
    CHECK(gun && gun->getId() == "gun" && gun->getMana() == 37.5f);
    CHECK(gun && gun->getTargetMode() == inventory::TurretTargetMode::Manual);
    CHECK(gun && gun->getSpells()[0] && !gun->getSpells()[1] && gun->getSpells()[2] && gun->getSpells()[2]->getStats().uses == 1);
    CHECK(!inventory.turretAt(1) && inventory.turretAt(2) && inventory.turretAt(2)->getId() == "cannon");
    CHECK(inventory.turretAt(2) && !inventory.turretAt(2)->getSpells()[0]); // not what its file loads it with

    // and saved again it says the same, so a run goes on being readable the way it was
    CHECK(saysAll(parts.save(), run->parts, "parts"));
}

TEST(a_ship_saved_as_version_3_keeps_its_hull_stats_and_cooldowns) {
    const auto run = readRun("run_v3.json");
    CHECK(run.has_value());
    if (!run) return;
    // made from its pilot again, then what was saved goes on top
    engine::ecs::ECS ecs;
    const auto ship = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(ship);
    ecs.addComponent<combat::Health>(ship);
    ecs.addComponent<pilots::PilotStats>(ship);
    ecs.addComponent<ship::Abilities>(ship).list.push_back({.name = "Overdrive", .cooldown = 12.f, .duration = 4.f});
    engine::saves::loadComponents(ecs, ship, run->ship);

    CHECK(ecs.getComponent<engine::ecs::Transform>(ship).getPosition() == sf::Vector2f(3293.75f, -435.5f));
    const auto& health = ecs.getComponent<combat::Health>(ship);
    CHECK(health.current == 62.5f && health.max == 125.f && health.invulnerabilityTime == 0.75f);
    // saved in the middle of an Overdrive: its end call halves the fire rate again
    const auto& stats = ecs.getComponent<pilots::PilotStats>(ship);
    CHECK(stats.fireRate == 2.f && stats.manaRecharge == 1.25f && stats.damage == 1.f);
    const auto* overdrive = ecs.getComponent<ship::Abilities>(ship).find("Overdrive");
    CHECK(overdrive && overdrive->remaining == 7.5f && overdrive->active == 1.5f && overdrive->cooldown == 12.f);
    CHECK(saysAll(engine::saves::saveComponents(ecs, ship), run->ship, "ship"));
}

TEST(items_lying_in_space_in_a_version_3_run_are_still_there) {
    const auto run = readRun("run_v3.json");
    CHECK(run && run->chunks.size() == 1);
    if (!run || run->chunks.size() != 1) return;
    const auto& chunk = run->chunks[0];
    CHECK(chunk.coord.x == 3 && chunk.coord.y == -4 && chunk.generator == "open_space" && chunk.entities.size() == 4);

    const auto catalog = smallCatalog();
    std::vector<inventory::Item> items;
    int scrap = 0;
    int gone = 0;
    for (const auto& entity : chunk.entities) {
        const auto pickup = engine::saves::savedComponent<inventory::Pickup>(entity);
        CHECK(pickup && pickup->lifeLeft == inventory::Pickup::Forever);
        if (entity.recipe.kind == world::recipe_kind::Scrap) {
            if (pickup) scrap += pickup->scrap;
            continue;
        }
        // as EntityFactory's maker of items reads it back
        CHECK(entity.recipe.kind == world::recipe_kind::Item && pickup && pickup->interact);
        const auto held = engine::saves::savedComponent<saves::HeldItem>(entity);
        CHECK(held.has_value());
        if (!held) continue;
        if (auto item = saves::loadItem(catalog, held->item)) {
            CHECK(saysAll(engine::saves::encode(saves::HeldItem{.item = saves::saveItem(*item)}), entity.components.at("HeldItem"),
                          item->getId()));
            items.push_back(std::move(*item));
        } else {
            ++gone; // its definition was removed: left out, and the rest still loads
        }
    }
    CHECK(scrap == 7 && gone == 1 && items.size() == 2);
    if (items.size() != 2) return;
    CHECK(items[0].getId() == "mend" && items[0].spell() && items[0].spell()->getStats().uses == 2);
    const auto* gun = items[1].turret();
    CHECK(gun && gun->getId() == "gun" && gun->getMana() == 12.5f && !gun->getSpells()[0] && gun->getSpells()[1]);
}
