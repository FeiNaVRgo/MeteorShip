// The relics there are, from their own files and scripts (assets/entities/relics,
// scripts/lua/relics), on a ship that holds them: that each does what its description says, and
// its card shows it. What any trait does is in TraitTests.cpp.

#include "TestFramework.h"

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/Texture.hpp>
#include <sol/sol.hpp>

#include "BareWorld.h"
#include "engine/Assets/AssetManager.h"
#include "engine/ECS/Transform.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"
#include "engine/Files/JsonFields.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Content/LoadContext.h"
#include "game/Enemies/Enemy.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Items/ItemTraits.h"
#include "game/Items/ItemTypes.h"
#include "game/Pilots/lua_pilot_bindings.h"

using namespace ms;
using inventory::ItemKind;

namespace {
    // the game's relics, with what their scripts use
    struct Relics : test::BareWorld {
        engine::scripting::ScriptManager scripts;
        engine::assets::AssetManager assets;
        sf::Texture blank;
        content::Catalog catalog;
        inventory::Inventory inventory;
        engine::ecs::Entity ship = makeShip();

        Relics() {
            engine::files::initDataRoot();
            auto& lua = scripts.state();
            engine::scripting::lua_sfml_bind(lua);
            auto ecsType = lua.new_usertype<engine::ecs::ECS>("ECS", sol::no_constructor);
            engine::scripting::lua_components_bind(lua, ecsType);
            pilots::lua_pilot_bind(lua);
            // (the game's own ecs:damage needs a running game: this only takes it off)
            ecsType["is_entity_alive"] = &engine::ecs::ECS::isEntityAlive;
            ecsType["damage"] = [](engine::ecs::ECS& ecs, const engine::ecs::Entity target, const float amount) {
                if (auto* health = ecs.tryGetComponent<combat::Health>(target)) (void)health->applyDamage(amount);
            };
            lua.safe_script("DamageType = { Fire = 1 }");
            // effects.<anything>(...) counts, and shows nothing
            lua.safe_script("shown = 0 effects = setmetatable({}, { __index = function() return function() shown = shown + 1 end end })");
            ecs.addComponent<engine::ecs::Transform>(ship);
            const content::DefinitionLoader loader{scripts, assets};
            for (const auto& entry : std::filesystem::directory_iterator(engine::files::dataPath("assets/entities/relics"))) {
                const auto path = entry.path();
                const auto file = engine::files::json::readObjectFile(path, "relic");
                assets.spriteMap.try_emplace(std::string(file.at("icon").as_string()), blank, sf::IntRect({0, 0}, {14, 14}), 1, std::nullopt);
                loader.loadItem(catalog, ItemKind::Relic, engine::files::json::Reader(file, path.string()));
            }
        }

        // the ship picks it up
        void take(const std::string& id) {
            const auto* relic = catalog.find(ItemKind::Relic, id);
            CHECK(relic != nullptr);
            if (relic) CHECK(inventory.store(*relic).has_value());
            wear(ship);
        }
        void wear(const engine::ecs::Entity whose) {
            ship::runChanges(world, whose, ship::setItemTraits(ecs, whose, items::traitsIn(inventory)));
        }
        void kill(const int times) {
            for (int kill = 0; kill < times; ++kill) ship::runTraits(world, ship, &ship::Trait::onKill, ecs.createEntity());
        }
        [[nodiscard]] int shown() { return scripts.state()["shown"].get<int>(); }

        // its card's numbers: "FIRE RATE +15%, HULL -10%"
        [[nodiscard]] std::string card(const std::string& id, const float strength = 1.f) const {
            const auto* relic = catalog.find(ItemKind::Relic, id);
            std::string text;
            if (!relic) return text;
            const auto info = items::ItemType<inventory::Relic>::describe(*relic->as<inventory::Relic>(), strength);
            for (const auto& [label, value, better] : info.stats) {
                text += (text.empty() ? "" : ", ") + label + " " + value + (better ? "!" : "");
            }
            return text;
        }
    };
}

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
    const auto enemyAt = [&](const float x) {
        const auto enemy = relics.ecs.createEntity();
        relics.ecs.addComponent<enemies::Enemy>(enemy);
        relics.ecs.addComponent<combat::Health>(enemy, combat::Health{.current = 30.f, .max = 30.f});
        relics.ecs.addComponent<engine::ecs::Transform>(enemy).setPosition({x, 0.f});
        return enemy;
    };
    const auto victim = enemyAt(0.f), near = enemyAt(100.f), distant = enemyAt(200.f);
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
