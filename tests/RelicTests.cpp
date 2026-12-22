// The relics there are, from their own files and scripts (assets/entities/relics,
// scripts/lua/relics), on a ship that holds them: that each does what its description says, and
// its card shows it. What any trait does is in TraitTests.cpp.

#include "TestFramework.h"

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
#include "engine/Saves/SavedEntity.h"
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionLoader.h"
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
            // effects.<anything>(...) counts, and shows nothing
            lua.safe_script("shown = 0 effects = setmetatable({}, { __index = function() return function() shown = shown + 1 end end })");
            ecs.addComponent<engine::ecs::Transform>(ship);
            const content::DefinitionLoader loader{scripts, assets};
            for (const char* id : {"coolant_loop", "salvage_heart", "phase_shell"}) {
                const auto path = engine::files::dataPath("assets/entities/relics/" + std::string(id) + ".json");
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
        [[nodiscard]] std::string card(const std::string& id) const {
            const auto* relic = catalog.find(ItemKind::Relic, id);
            std::string text;
            if (!relic) return text;
            for (const auto& [label, value] : items::describe(*relic).stats) text += (text.empty() ? "" : ", ") + label + " " + value;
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
                                     .duration = shell->duration, .trait = shell->owner.get()};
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
    const boost::json::object stone{{"id", "stone"}, {"name", "A stone"}};
    CHECK_THROWS(loader.loadItem(relics.catalog, ItemKind::Relic, engine::files::json::Reader(stone, "stone.json")));
}
