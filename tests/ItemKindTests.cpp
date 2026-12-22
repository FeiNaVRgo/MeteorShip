// Everything a kind of item (inventory::ItemKind) has to have, checked for every kind there is:
// its definition files, the catalog, loot, the shop, the inventory, saves, what is found and
// unlocked, pilots' kits, its card and the collection. A new kind that one of them forgot fails
// here by name, since most of them say nothing by themselves.
//
// A new kind needs nothing here: its samples are read as its files are (sampleCatalog), from the
// little every item's file says. What is special about one kind is tested elsewhere
// (ItemTests.cpp, InventoryTests.cpp).

#include "TestFramework.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SFML/Graphics/Texture.hpp>
#include <boost/json.hpp>
#include <sol/sol.hpp>

#include "UiLook.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Core/Random.h"
#include "engine/Core/Reflection.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"
#include "engine/Platform/Steam.h"
#include "engine/Saves/Serialization.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/ItemKind.h"
#include "game/Items/ItemTypes.h"
#include "game/Pilots/PilotRegistry.h"
#include "game/Pilots/Pilots.h"
#include "game/Run/Loot.h"
#include "game/Run/RunSaveFile.h"
#include "game/Run/Shop.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/RunState.h"
#include "game/Saves/UnlockRegistry.h"
#include "game/Saves/UnlockRules.h"
#include "game/Saves/Unlocks.h"
#include "ui/Graph/Theme.h"
#include "ui/Lua/UiRegistry.h"

using namespace ms;
using inventory::AllItemKinds;
using inventory::ItemKind;
using inventory::ItemRef;
using inventory::pluralOf;

namespace {
    std::string kindName(const ItemKind kind) { return std::string(inventory::nameOf(kind)); }
    // the sample ones: open from the start, locked, and one only enemies have
    std::string openId(const ItemKind kind) { return "open_" + kindName(kind); }
    std::string lockedId(const ItemKind kind) { return "locked_" + kindName(kind); }
    std::string enemyId(const ItemKind kind) { return "enemy_" + kindName(kind); }

    // three items of each kind, from files that say no more than they have to
    content::Catalog sampleCatalog() {
        engine::scripting::ScriptManager scripts;
        engine::assets::AssetManager assets;
        static const sf::Texture blank; // the items keep pointing at it
        assets.spriteMap.try_emplace("sample", blank, sf::IntRect({0, 0}, {8, 8}), 1, std::nullopt);
        const content::DefinitionLoader loader{scripts, assets};
        content::Catalog catalog;
        const auto add = [&](const ItemKind kind, const std::string& id, boost::json::object says) {
            says["id"] = id;
            says["name"] = "The " + id;
            says["icon"] = "sample";
            says["stats"] = kind == ItemKind::Turret ? boost::json::object{{"capacity", 2}} : boost::json::object{};
            if (kind == ItemKind::Relic) {
                says["origin"] = "fire";
                says["quality"] = "common";
            }
            loader.loadItem(catalog, kind, engine::files::json::Reader(says, id));
        };
        for (const auto kind : AllItemKinds) {
            add(kind, openId(kind), {{"starting", true}, {"price", 30}});
            add(kind, lockedId(kind), {{"price", 60}, {"locked", "Clear wave 5"}});
            add(kind, enemyId(kind), {{"enemy_only", true}});
        }
        return catalog;
    }

    // CHECK that says which kind it was
    void checkFor(const ItemKind kind, const bool passed, const char* what, const int line) {
        if (!passed) test::fail(__FILE__, line, (kindName(kind) + ": " + what).c_str());
    }
#define CHECK_KIND(kind, condition) checkFor(kind, static_cast<bool>(condition), #condition, __LINE__)

    // what a save of the inventory names, wherever in it
    bool holds(const inventory::Inventory& inventory, const std::string& id) {
        return boost::json::serialize(engine::saves::encode(saves::saveInventory(inventory))).contains("\"" + id + "\"");
    }

    struct TempFolder {
        std::filesystem::path path;
        TempFolder() {
            std::random_device device;
            path = std::filesystem::temp_directory_path() / ("meteorship-item-kind-test-" + std::to_string(device()));
            std::filesystem::create_directories(path);
        }
        ~TempFolder() {
            std::error_code ignore;
            std::filesystem::remove_all(path, ignore);
        }
        TempFolder(const TempFolder&) = delete;
        TempFolder& operator=(const TempFolder&) = delete;
    };

    // a Lua state with what pilots and unlock rules are defined with
    void installRegistries(sol::state& lua) {
        lua.open_libraries(sol::lib::base, sol::lib::string, sol::lib::table, sol::lib::math);
        pilots::installPilotRegistry(lua);
        saves::installUnlockRegistry(lua);
        lua.new_usertype<saves::SaveFileRef>("SaveFile", sol::no_constructor, "best_wave",
            sol::readonly_property([](const saves::SaveFileRef& save) { return save.get().bestWave; }));
    }

    bool runs(sol::state& lua, const std::string& code) { return lua.safe_script(code, sol::script_pass_on_error).valid(); }

    // the JSON definitions in assets/entities/<folder>
    std::vector<boost::json::object> filesIn(const std::string& folder) {
        std::vector<boost::json::object> files;
        const auto path = engine::files::dataPath("assets/entities/" + folder);
        if (!std::filesystem::is_directory(path)) return files;
        for (const auto& file : std::filesystem::directory_iterator(path)) {
            if (file.path().extension() == ".json") files.push_back(engine::files::json::readObjectFile(file.path(), "definition"));
        }
        return files;
    }
}

TEST(every_item_kind_is_listed_once_and_in_order) {
    std::string listed;
    for (const auto kind : AllItemKinds) listed += (listed.empty() ? "" : ", ") + kindName(kind);
    // nameOf spells a kind as its enumerator, and AllItemKinds leaves none out
    if (listed != engine::core::enumNameList<ItemKind>()) {
        std::printf("  AllItemKinds: %s; ItemKind: %s\n", listed.c_str(), engine::core::enumNameList<ItemKind>().c_str());
    }
    CHECK(listed == engine::core::enumNameList<ItemKind>());
    for (std::size_t i = 0; i < AllItemKinds.size(); ++i) {
        const auto kind = AllItemKinds[i];
        CHECK_KIND(kind, static_cast<std::size_t>(kind) == i); // PerItemKind and Item count on it
        CHECK_KIND(kind, inventory::itemKindNamed(kindName(kind)) == kind);
        CHECK_KIND(kind, saves::isKnownKind(kindName(kind)));
        CHECK_KIND(kind, kindName(kind) != saves::PilotKind);
    }
}

TEST(every_item_kind_has_shipped_definitions_that_all_load) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    // what the items' scripts use as they load
    engine::scripting::lua_sfml_bind(scripts.state());
    scripts.state().safe_script("game = {} effects = { every_frame = function() end }");
    engine::assets::AssetManager assets;
    // Blank pictures under every name the files use, since a real one needs a window. For the
    // same reason the turrets without an icon can't be drawn one here: that is logged, and they
    // load without.
    const sf::Texture blank;
    for (const auto kind : AllItemKinds) {
        for (const auto& file : filesIn(pluralOf(kind))) {
            for (const char* key : {"icon", "projectile_sprite"}) {
                const auto* sprite = file.if_contains(key);
                if (!sprite || !sprite->is_string()) continue;
                assets.spriteMap.try_emplace(std::string(sprite->as_string()), blank, sf::IntRect({0, 0}, {8, 8}), 1, std::nullopt);
            }
        }
    }
    content::Catalog catalog;
    content::DefinitionLoader{scripts, assets}.loadItems(catalog);
    for (const auto kind : AllItemKinds) {
        const auto files = filesIn(pluralOf(kind));
        CHECK_KIND(kind, !files.empty());
        for (const auto& file : files) {
            // a file that is skipped is only logged
            const std::string id(file.at("id").as_string());
            if (!catalog.find(kind, id)) std::printf("  %s wasn't loaded\n", id.c_str());
            CHECK_KIND(kind, catalog.find(kind, id));
            // it looks like one of its kind's looks, or as the kind is called
            const auto* item = catalog.find(kind, id);
            if (!item) continue;
            const auto look = items::describe(*item).look;
            const auto looks = items::infoOf(kind).looks;
            CHECK_KIND(kind, looks.empty() ? look == kindName(kind) : std::ranges::contains(looks, look));
            CHECK_KIND(kind, item->visit([&](const auto& held) { return items::lookOf(held) == look; }));
        }
        CHECK_KIND(kind, !catalog.getPlayerItems(kind).empty());
    }
}

TEST(the_catalog_keeps_every_item_kind) {
    const auto catalog = sampleCatalog();
    using Ids = std::vector<std::string>;
    for (const auto kind : AllItemKinds) {
        const auto* item = catalog.find(kind, openId(kind));
        CHECK_KIND(kind, item && item->kind() == kind && item->getId() == openId(kind) && !item->getName().empty());
        CHECK_KIND(kind, item && item->ref() == (ItemRef{kind, openId(kind)}));
        CHECK_KIND(kind, catalog.find(kind, enemyId(kind)));
        CHECK_KIND(kind, catalog.getPlayerItems(kind) == Ids({openId(kind), lockedId(kind)}));
        CHECK_KIND(kind, catalog.getStartingItems()[kind] == Ids({openId(kind)}));
        CHECK_KIND(kind, catalog.lockedHint(kind, lockedId(kind)) == "Clear wave 5");
        for (const auto other : AllItemKinds) {
            if (other != kind) CHECK_KIND(kind, !catalog.find(other, openId(kind)));
        }
    }
}

TEST(every_item_kind_drops_and_is_sold) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    engine::assets::AssetManager assets;
    const auto catalog = sampleCatalog();
    auto loot = catalog.getLoot();
    // the shipped shop's table offers every kind
    for (auto& table : content::DefinitionLoader{scripts, assets}.loadLootTables()) {
        if (table.id == "shop") loot.addTable(std::move(table));
    }
    CHECK(loot.hasTable("shop"));
    engine::core::Random random(11);
    std::set<std::string> offered;
    for (int i = 0; i < 400; ++i) {
        for (const auto& drop : loot.roll("shop", {.wave = 1}, random)) {
            if (drop.item) offered.insert(drop.item->id);
        }
    }

    using Kind = content::LootEntry::Kind;
    for (const auto kind : AllItemKinds) {
        CHECK_KIND(kind, offered.contains(openId(kind)) && offered.contains(lockedId(kind)) && !offered.contains(enemyId(kind)));

        // the lines that ask for any of the kind, name one, or name it by its id alone
        loot.addTable({.id = "any", .entries = {{.kind = Kind::Any, .item = kind}}});
        loot.addTable({.id = "one", .entries = {{.kind = Kind::Item, .item = kind, .id = openId(kind)}}});
        loot.addTable({.id = "by_id", .entries = {{.kind = Kind::ItemId, .id = openId(kind)}}});
        const inventory::ItemFilter open = [&](const ItemKind, const std::string_view id) { return id == openId(kind); };
        const inventory::ItemFilter none = [](const ItemKind, const std::string_view) { return false; };
        for (const char* table : {"any", "one", "by_id"}) {
            const auto drops = loot.roll(table, {.available = &open}, random);
            CHECK_KIND(kind, drops.size() == 1 && drops[0].item == (ItemRef{kind, openId(kind)}));
            CHECK_KIND(kind, loot.roll(table, {.available = &none}, random).empty());
        }

        // sold, bought, and the visit saved and carried on
        run::Shop shop;
        shop.setCatalog(catalog.getShopItems());
        shop.setPicker([&](std::size_t) { return std::vector<ItemRef>{{kind, openId(kind)}, {kind, enemyId(kind)}}; });
        shop.open(random.engine());
        CHECK_KIND(kind, shop.getOffers().size() == 1 && shop.getOffers()[0].item.price == 30);
        int scrap = 100;
        CHECK_KIND(kind, shop.buy(0, scrap) && scrap == 70);
        run::Shop again;
        again.setCatalog(catalog.getShopItems());
        again.restore(engine::saves::decode<run::Shop::State>(engine::saves::encode(shop.state())));
        CHECK_KIND(kind, again.getOffers().size() == 1 && again.getOffers()[0].sold && again.getOffers()[0].item.kind == kind);
    }
}

TEST(the_inventory_takes_every_item_kind_as_its_descriptor_says) {
    const auto catalog = sampleCatalog();
    inventory::Inventory inventory;
    for (const auto kind : AllItemKinds) {
        const auto& item = *catalog.find(kind, openId(kind));
        const auto& other = *catalog.find(kind, lockedId(kind));
        const auto& info = items::infoOf(kind);
        CHECK_KIND(kind, inventory.slotCount(kind) == info.slots);
        CHECK_KIND(kind, !inventory.whyNot(item) && !inventory.has(kind, openId(kind)));
        const auto first = inventory.store(item);
        CHECK_KIND(kind, first && inventory.hasItem(*first) && inventory.itemName(*first) == item.getName());
        CHECK_KIND(kind, first && first->kind == kind && inventory.has(kind, openId(kind)));

        // one of each, or as many as there are
        CHECK_KIND(kind, inventory.takesAnother(kind, openId(kind)) == !info.oneOfEach && inventory.takesAnother(kind, lockedId(kind)));
        if (info.oneOfEach) {
            const auto refusal = inventory.whyNot(item);
            CHECK_KIND(kind, refusal && refusal->message == "You already have " + item.getName() + ".");
            CHECK_KIND(kind, !inventory.store(item) && inventory.store(other));
        } else {
            // until its slots are full; a list never is. The kinds don't take each other's room
            const std::size_t most = info.slots > 0 ? info.slots : 50;
            for (std::size_t held = 1; held < most; ++held) CHECK_KIND(kind, inventory.store(item));
            CHECK_KIND(kind, inventory.whyNot(other).has_value() == (info.slots > 0));
        }
        if (const auto refusal = inventory.whyNot(item)) {
            CHECK_KIND(kind, refusal->message.contains(item.getName()) && refusal->prompt.contains(item.getName()) && !refusal->button.empty());
            const auto version = inventory.getVersion();
            CHECK_KIND(kind, !inventory.store(item) && inventory.getVersion() == version);
        }

        // out again, as what it was; a list closes up, a slot stays, empty
        const auto count = inventory.slotCount(kind);
        const auto version = inventory.getVersion();
        const auto taken = first ? inventory.take(*first) : std::nullopt;
        CHECK_KIND(kind, taken && taken->ref() == item.ref() && inventory.getVersion() != version);
        CHECK_KIND(kind, inventory.slotCount(kind) == (info.slots > 0 ? count : count - 1));
        CHECK_KIND(kind, !inventory.whyNot(item) && inventory.store(item));
    }
    // emptied for a new run, with the slots it had
    inventory.clear();
    for (const auto kind : AllItemKinds) {
        CHECK_KIND(kind, !holds(inventory, openId(kind)) && inventory.slotCount(kind) == items::infoOf(kind).slots);
    }
}

TEST(every_item_kind_comes_back_from_a_saved_run) {
    const auto catalog = sampleCatalog();
    inventory::Inventory inventory;
    for (const auto kind : AllItemKinds) {
        const auto& item = *catalog.find(kind, openId(kind));
        // lying in space, through the text of a file
        const auto text = boost::json::serialize(engine::saves::encode(saves::saveItem(item)));
        const auto saved = engine::saves::decode<saves::ItemSave>(boost::json::parse(text));
        const auto back = saves::loadItem(catalog, saved);
        CHECK_KIND(kind, back && back->ref() == item.ref());
        CHECK_KIND(kind, !saves::loadItem(content::Catalog{}, saved)); // its definition is gone
        CHECK_KIND(kind, inventory.store(item));
    }
    // and carried, all of them at once
    const auto text = boost::json::serialize(engine::saves::encode(saves::saveInventory(inventory)));
    inventory::Inventory carriedOn;
    saves::loadInventory(catalog, engine::saves::decode<saves::InventorySave>(boost::json::parse(text)), carriedOn);
    for (const auto kind : AllItemKinds) CHECK_KIND(kind, holds(carriedOn, openId(kind)));
}

TEST(every_item_kind_is_found_and_unlocked_in_its_save_file) {
    const TempFolder folder;
    saves::Profiles profiles{folder.path / "saves", folder.path / "backups"};
    const auto catalog = sampleCatalog();
    sol::state lua;
    installRegistries(lua);
    engine::platform::Steam steam;
    run::CurrentRun run;
    run::RunSaveFile file{run, profiles, catalog, lua, steam};
    profiles.create(0);
    file.choose({.profile = 0, .slot = 0});
    const auto found = [&](const ItemKind kind, const std::string& id) { return saves::hasFound(*profiles.get(0), kindName(kind), id); };

    inventory::Inventory carried;
    for (const auto kind : AllItemKinds) {
        // picked up or bought; carried from the start
        CHECK_KIND(kind, !found(kind, lockedId(kind)));
        file.markFound(*catalog.find(kind, lockedId(kind)));
        CHECK_KIND(kind, found(kind, lockedId(kind)) && !found(kind, openId(kind)));
        CHECK_KIND(kind, carried.store(*catalog.find(kind, openId(kind))));

        CHECK_KIND(kind, file.isAvailable(kind, openId(kind)) && !file.isAvailable(kind, lockedId(kind)));
        CHECK_KIND(kind, runs(lua, "unlocks.rule('" + kindName(kind) + "', '" + lockedId(kind) +
                                       "', function(save) return save.best_wave >= 5 end)"));
    }
    file.markFound(carried);
    file.recordWaveCleared(5); // runs the rules
    const auto news = file.takeNews();
    for (const auto kind : AllItemKinds) {
        CHECK_KIND(kind, found(kind, openId(kind)));
        CHECK_KIND(kind, file.isAvailable(kind, lockedId(kind)));
        CHECK_KIND(kind, std::ranges::any_of(news, [&](const run::RunSaveFile::News& item) {
            return item.kind == kindName(kind) && item.id == lockedId(kind) && item.name == "The " + lockedId(kind);
        }));
    }
    CHECK(!runs(lua, "unlocks.rule('no_such_kind', 'x', function() return true end)"));
}

TEST(every_item_kind_can_be_in_a_pilots_kit) {
    const auto catalog = sampleCatalog();
    sol::state lua;
    installRegistries(lua);
    std::string kit;
    for (const auto kind : AllItemKinds) {
        // a list of ids and nothing else; the registry has to know the kind
        CHECK_KIND(kind, !runs(lua, "pilots.define('wrong', { loadout = { " + pluralOf(kind) + " = 3 } })"));
        CHECK_KIND(kind, !runs(lua, "pilots.define('wrong', { loadout = { " + pluralOf(kind) + " = { 3 } } })"));
        kit += pluralOf(kind) + " = { '" + openId(kind) + "' }, ";
    }
    CHECK(runs(lua, "pilots.define('collector', { loadout = { " + kit + "} })"));
    const auto pilot = pilots::readPilot(lua, "collector");
    CHECK(pilot && pilot->loadout);
    if (!pilot || !pilot->loadout) return;
    inventory::Inventory inventory;
    catalog.equip(inventory, *pilot->loadout);
    for (const auto kind : AllItemKinds) CHECK_KIND(kind, holds(inventory, openId(kind)));
    // a kind there isn't, or one misspelt, is said to be wrong
    CHECK(!runs(lua, "pilots.define('wrong', { loadout = { no_such_kinds = {} } })"));
}

TEST(every_item_kind_has_a_card_in_colours_of_its_own) {
    test::useGameLook();
    const auto catalog = sampleCatalog();
    std::set<std::string> cards;
    for (const auto kind : AllItemKinds) {
        const auto& item = *catalog.find(kind, openId(kind));
        const auto info = items::describe(item);
        CHECK_KIND(kind, info.name == item.getName() && !info.kind.empty());
        CHECK_KIND(kind, info.icon == item.getIcon()); // its own picture, not a copy's
        // its line and its fill, in look.json; without them it gets a plain slot's
        CHECK_KIND(kind, !info.look.empty() && cards.insert(info.look).second);
        CHECK_KIND(kind, ui::graph::theme().find(info.look) && ui::graph::theme().find(info.look + "-fill"));
        for (const auto one : items::infoOf(kind).looks) {
            const std::string look(one);
            CHECK_KIND(kind, ui::graph::theme().find(look) && ui::graph::theme().find(look + "-fill"));
        }
    }
}

TEST(the_collection_shows_every_item_kind) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    ui::lua::installUiRegistry(lua);
    (void)scripts.load("scripts/lua/ui/collection.lua");
    // what the screen reads: a tab for each kind and one thing in it, named for it (as
    // collection.list has them)
    std::string lists = "pilots = {}, ", tabs = "{ key = 'pilots', name = 'PILOTS' }, ";
    for (const auto kind : AllItemKinds) {
        lists += pluralOf(kind) + " = { { name = '" + openId(kind) + "', state = 'found', detail = '', item = { line = 'x', fill = 'x' } } }, ";
        tabs += "{ key = '" + pluralOf(kind) + "', name = '" + pluralOf(kind) + "' }, ";
    }
    lists += "tabs = { " + tabs + "}";
    const auto shown = lua.safe_script(R"lua(
        saves = { selected = function() return 1 end, file = function() return { name = "Test" } end }
        collection = { list = function() return { )lua" + lists + R"lua( } end }
        local screen = setmetatable({ model = {} }, { __index = ui.controllers.collection })
        screen:initialize()
        -- the names on every tab, each with its item's colours
        local names, tabs = {}, #screen.model.tabs
        for i = 1, tabs do
            screen:tab({ item = { index = i } })
            for _, entry in ipairs(screen.model.entries) do names[entry.shown_name] = entry.line == 'x' and entry.fill == 'x' end
        end
        return names
    )lua", sol::script_pass_on_error);
    if (!shown.valid()) std::printf("  %s\n", shown.get<sol::error>().what());
    CHECK(shown.valid());
    if (!shown.valid()) return;
    const sol::table names = shown;
    for (const auto kind : AllItemKinds) CHECK_KIND(kind, names[openId(kind)].get_or(false));
}

TEST(the_loadout_shows_what_the_ship_holds_of_every_item_kind) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    auto& lua = scripts.state();
    ui::lua::installUiRegistry(lua);
    (void)scripts.load("scripts/lua/ui/loadout.lua");
    // the model as the run scene writes it, with a list for each kind; the card asked for is noted
    std::string lists;
    for (const auto kind : AllItemKinds) {
        const auto slot = "{ collection = '" + pluralOf(kind) + "', index = 1, full = true, kind = '" + kindName(kind) + "' }";
        lists += "{ title = 'X', slots = { " + slot + " } }, ";
    }
    const auto result = lua.safe_script(R"lua(
        cards = {}
        run = { card = function(slot) cards[slot.collection] = slot.index return {} end, can_move = function() return false end }
        local box = { x = 0, y = 0, width = 10, height = 10 }
        local screen = setmetatable({ panel = box, card = box, view = box, close_key = {} }, { __index = ui.controllers.loadout })
        screen.model = { mounts = {}, backpack = { { collection = "backpack", index = 1, full = true, kind = "modifier" },
                                                   { collection = "backpack", index = 2, full = false, kind = "empty" } },
                         lists = { )lua" + lists + R"lua( } }
        screen:initialize()
        screen:update(0.1)
        local one, two = screen.model.backpack[1], screen.model.backpack[2]
        assert(one.state == "" and one.line == "modifier" and one.fill == "modifier-fill")
        assert(two.state == "empty" and two.line == false and two.fill == false)
        for _, list in ipairs(screen.model.lists) do
            local slot = list.slots[1]
            assert(slot.line == slot.kind and slot.fill == slot.kind .. "-fill")
            -- under the mouse: its card, and the stylesheet's colours for that
            screen:enter({ item = slot })
            screen:update(0.1)
            assert(slot.line == false and cards[slot.collection] == 1)
            screen:leave({ item = slot })
        end
        -- dragged, over a slot that won't have it: the drag's looks for both
        screen:drag({ item = one })
        screen:drag_over({ item = two, payload = one })
        screen:update(0.1)
        assert(one.state == " source" and one.line == false and two.state == "empty refused")
    )lua", sol::script_pass_on_error);
    if (!result.valid()) std::printf("  %s\n", result.get<sol::error>().what());
    CHECK(result.valid());
}
