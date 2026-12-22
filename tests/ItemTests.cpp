// Items of either kind: ItemKind's names and numbers (save files hold them), an Item around
// a spell or a turret, the inventory taking and giving either, the Catalog's by kind, and
// their saved form.

#include "TestFramework.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <boost/json.hpp>

#include "engine/Saves/Serialization.h"
#include "game/Content/Catalog.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/ItemKind.h"
#include "game/Items/ItemTypes.h"
#include "game/Run/Shop.h"
#include "game/Saves/RunState.h"
#include "game/Saves/Unlocks.h"

using namespace ms;
using inventory::Item;
using inventory::ItemKind;
using inventory::ItemRef;
using inventory::SlotAddress;

namespace {
    inventory::Spell bolt(const std::string& name = "Bolt", const std::optional<int> uses = std::nullopt) {
        inventory::Spell spell{name, inventory::Projectile{inventory::ProjectileStats{.damage = 3.f, .lifeTime = 1.f}}};
        spell.getStats().uses = uses;
        return spell;
    }

    inventory::Turret gun(const std::string& name = "Gun", const std::size_t capacity = 2) {
        return inventory::Turret{name, std::nullopt, {.capacity = capacity}};
    }

    inventory::PerItemKind<std::size_t> twoSlotsAndAMount() {
        inventory::PerItemKind<std::size_t> counts;
        counts[ItemKind::Spell] = 2;
        counts[ItemKind::Turret] = 1;
        return counts;
    }

    // two spells the player can have, one only enemies do, and two turrets; "cannon" is locked
    content::Catalog smallCatalog() {
        content::Catalog catalog;
        catalog.add(items::SpellDefinition{{.id = "bolt", .starting = true, .price = 25}, "projectile", bolt()});
        catalog.add(items::SpellDefinition{{.id = "mend", .price = 50}, "utility", bolt("Mend", 5)});
        catalog.add(items::SpellDefinition{{.id = "claw", .enemyOnly = true, .starting = true}, "projectile", bolt("Claw")});
        catalog.add(items::TurretDefinition{{.id = "gun", .starting = true, .price = 80}, gun(), {"bolt"}});
        catalog.add(items::TurretDefinition{{.id = "cannon", .price = 90, .locked = "Reach wave 5."}, gun("Cannon", 3), {}});
        return catalog;
    }
}

TEST(item_kinds_keep_their_names_and_numbers) {
    // saved runs hold the number (the shop's offers), save files, Lua and the JSON the name
    CHECK(static_cast<int>(ItemKind::Spell) == 0 && static_cast<int>(ItemKind::Turret) == 1);
    CHECK(inventory::nameOf(ItemKind::Spell) == "spell" && inventory::nameOf(ItemKind::Turret) == "turret");
    for (const auto kind : inventory::AllItemKinds) CHECK(inventory::itemKindNamed(inventory::nameOf(kind)) == kind);
    CHECK(!inventory::itemKindNamed("pilot") && !inventory::itemKindNamed(""));
    // what can be unlocked: every kind of item, and pilots
    CHECK(saves::isKnownKind("spell") && saves::isKnownKind("turret") && saves::isKnownKind("pilot"));
    CHECK(!saves::isKnownKind("ship"));
}

TEST(a_shop_saved_before_items_had_one_kind_still_loads) {
    // as a run file from before has it
    const auto saved = boost::json::parse(
        R"({"offers":[{"item":{"kind":0,"id":"mend","name":"Old name","price":1},"sold":false},)"
        R"({"item":{"kind":1,"id":"gun","name":"Gun","price":80},"sold":true}],"rerolls":2})");
    const auto state = engine::saves::decode<run::Shop::State>(saved);
    CHECK(state.offers.size() == 2 && state.rerolls == 2);
    CHECK(state.offers[0].item.kind == ItemKind::Spell && state.offers[1].item.kind == ItemKind::Turret);

    const auto catalog = smallCatalog();
    run::Shop shop;
    shop.setCatalog(catalog.getShopItems());
    shop.restore(state);
    CHECK(shop.getOffers().size() == 2);
    CHECK(shop.getOffers()[0].item.name == "Mend" && shop.getOffers()[0].item.price == 50); // today's
    CHECK(shop.getOffers()[1].item.id == "gun" && shop.getOffers()[1].sold);
    // and it is written the same way: the kind is a number beside the id
    const auto again = engine::saves::encode(shop.state());
    const auto& item = again.at("offers").as_array()[1].at("item").as_object();
    CHECK(item.at("kind").to_number<int>() == 1 && item.at("id").as_string() == "gun");
}

TEST(an_item_is_the_spell_or_turret_it_was_made_from) {
    auto mend = bolt("Mend", 4);
    mend.setId("mend");
    const Item spell = mend;
    CHECK(spell.kind() == ItemKind::Spell && spell.getName() == "Mend" && spell.getId() == "mend");
    CHECK((spell.ref() == ItemRef{ItemKind::Spell, "mend"}));
    CHECK(spell.spell() && spell.spell()->getStats().uses == 4 && !spell.turret());
    CHECK(!spell.getIcon());

    auto loaded = gun("Repeater", 3);
    CHECK(loaded.setSpell(1, bolt()));
    Item turret = std::move(loaded);
    turret.setId("repeater");
    CHECK((turret.ref() == ItemRef{ItemKind::Turret, "repeater"}));
    CHECK(turret.turret() && turret.turret()->getSpells()[1] && !turret.spell());
    // its card is the turret's own
    CHECK(items::describe(turret).kind == "Turret" && items::describe(turret).name == "Repeater");
    CHECK(items::describe(spell).kind == items::describe(mend).kind);

    // visit hands out the real thing, and from a moved item it can be taken
    const auto name = std::move(turret).visit([](auto held) { return held.getName(); });
    CHECK(name == "Repeater");
}

TEST(the_inventory_stores_and_gives_back_either_kind) {
    inventory::Inventory inventory{twoSlotsAndAMount()};
    CHECK((inventory.store(bolt("A", 3)) == SlotAddress{ItemKind::Spell, 0}));
    auto loaded = gun();
    CHECK(loaded.setSpell(0, bolt("Inside")));
    CHECK((inventory.store(std::move(loaded)) == SlotAddress{ItemKind::Turret, 0}));

    // the one mount is taken; a spell still fits, and what doesn't changes nothing
    CHECK(inventory.whyNot(gun("Second")) && !inventory.whyNot(bolt("B")));
    const auto version = inventory.getVersion();
    CHECK(!inventory.store(gun("Second")));
    CHECK(inventory.getVersion() == version && inventory.turretAt(0)->getName() == "Gun");
    CHECK(inventory.store(bolt("B")).has_value() && inventory.whyNot(bolt("C")) && !inventory.store(bolt("C")));

    // out again, from each kind of slot, as they were
    const auto spell = inventory.take({ItemKind::Spell, 0});
    CHECK(spell && spell->spell() && spell->getName() == "A" && spell->spell()->getStats().uses == 3);
    const auto inside = inventory.take({ItemKind::Spell, 0, 0});
    CHECK(inside && inside->getName() == "Inside");
    const auto turret = inventory.take({ItemKind::Turret, 0});
    CHECK(turret && turret->turret() && !turret->turret()->getSpells()[0]);
    CHECK(!inventory.whyNot(gun()) && !inventory.whyNot(bolt()));
    // nothing there any more, or no such slot
    CHECK(!inventory.take({ItemKind::Spell, 0}));
    CHECK(!inventory.take({ItemKind::Turret, 0}));
    CHECK(!inventory.take({ItemKind::Spell, 0, 0}));
    CHECK(!inventory.take({ItemKind::Spell, 99}));
}

TEST(an_item_only_goes_into_a_slot_of_its_kind) {
    inventory::Inventory inventory{twoSlotsAndAMount()};
    CHECK(!inventory.put({ItemKind::Turret, 0}, bolt()) && !inventory.put({ItemKind::Spell, 0}, gun()));
    CHECK(!inventory.put({ItemKind::Spell, 2}, bolt()) && !inventory.put({ItemKind::Spell, 0, 0}, bolt())); // no such slot, no turret there
    CHECK(inventory.getVersion() == 0);
    CHECK(inventory.put({ItemKind::Turret, 0}, gun()) && inventory.put({ItemKind::Spell, 1, 0}, bolt("Inside")));
    CHECK(inventory.put({ItemKind::Spell, 1}, bolt("A")) && inventory.put({ItemKind::Spell, 1}, bolt("B"))); // in A's place
    CHECK(inventory.itemName({ItemKind::Spell, 1}) == "B" && inventory.itemName({ItemKind::Spell, 1, 0}) == "Inside");
    // what is in a turret isn't what the ship has on it
    CHECK(inventory.slots<inventory::Spell>().size() == 2 && !inventory.slots<inventory::Spell>()[0]);
    inventory.clear();
    CHECK(!inventory.hasItem({ItemKind::Spell, 1}) && !inventory.turretAt(0) && inventory.slotCount(ItemKind::Spell) == 2);
}

TEST(the_player_reads_why_an_item_isnt_taken) {
    inventory::Inventory full{inventory::PerItemKind<std::size_t>{}}; // no slots at all
    const auto spell = full.whyNot(bolt("Arc Lance"));
    CHECK(spell && spell->message == "No free spell slot for Arc Lance. Throw something out to make room.");
    CHECK(spell && spell->button == "NO SLOT" && spell->prompt == "No room for Arc Lance - throw something out");
    const auto turret = full.whyNot(gun("Repeater"));
    CHECK(turret && turret->message == "No free turret mount for Repeater. Throw one out to make room.");
    CHECK(turret && turret->button == "NO MOUNT");
}

TEST(the_catalog_finds_items_by_kind_and_id) {
    const auto catalog = smallCatalog();
    CHECK(catalog.find(ItemKind::Spell, "bolt") && catalog.find(ItemRef{ItemKind::Turret, "gun"}));
    CHECK(!catalog.find(ItemKind::Turret, "bolt") && !catalog.find(ItemKind::Spell, "gun")); // the other kind's id
    CHECK(!catalog.find(ItemKind::Spell, "missing"));
    CHECK(catalog.find<inventory::Spell>("mend") && catalog.find<inventory::Spell>("mend")->getId() == "mend"); // it knows what it is
    CHECK(catalog.find<inventory::Spell>("claw") != nullptr); // enemies use it
    // a turret comes with its usual spells
    const auto* turret = catalog.find<inventory::Turret>("gun");
    CHECK(turret && turret->getSpells()[0] && turret->getSpells()[0]->getId() == "bolt");

    // what the player can have: never an enemy_only one
    using Ids = std::vector<std::string>;
    CHECK(catalog.getPlayerItems(ItemKind::Spell) == Ids({"bolt", "mend"}));
    CHECK(catalog.getPlayerItems(ItemKind::Turret) == Ids({"gun", "cannon"}));
    CHECK(catalog.getStartingItems()[ItemKind::Spell] == Ids({"bolt"}));
    CHECK(catalog.getStartingItems()[ItemKind::Turret] == Ids({"gun"}));
    CHECK(catalog.getShopItems().size() == 4 && catalog.getShopItems()[2].kind == ItemKind::Turret);
    CHECK(catalog.getLoot().hasItem(ItemKind::Spell, "mend") && !catalog.getLoot().hasItem(ItemKind::Spell, "claw"));
    CHECK(catalog.lockedHint(ItemKind::Turret, "cannon") == "Reach wave 5.");
    CHECK(catalog.lockedHint(ItemKind::Turret, "gun").empty() && catalog.lockedHint(ItemKind::Spell, "cannon").empty());
}

TEST(a_starting_kit_leaves_out_what_the_player_cant_have) {
    const auto catalog = smallCatalog();
    inventory::Inventory inventory{twoSlotsAndAMount()};
    inventory::Kit kit;
    kit[ItemKind::Turret] = {"missing", "gun", "cannon"};
    kit[ItemKind::Spell] = {"claw", "mend", "bolt", "bolt"};
    catalog.equip(inventory, kit);
    CHECK(inventory.turretAt(0) && inventory.turretAt(0)->getId() == "gun"); // one mount: the cannon doesn't fit
    const auto idIn = [&](const std::size_t slot) {
        const auto* spell = inventory.spellAt({ItemKind::Spell, slot});
        return spell ? spell->getId() : std::string();
    };
    CHECK(idIn(0) == "mend" && idIn(1) == "bolt");
}

TEST(a_saved_item_comes_back_as_it_was) {
    const auto catalog = smallCatalog();
    inventory::Spell mend = *catalog.find<inventory::Spell>("mend");
    mend.getStats().uses = 2;
    const auto savedSpell = saves::saveItem(mend);
    CHECK(savedSpell.as<inventory::Spell>() && savedSpell.as<inventory::Spell>()->id == "mend" && !savedSpell.as<inventory::Turret>());
    const auto spell = saves::loadItem(catalog, savedSpell);
    CHECK(spell && spell->spell() && spell->spell()->getStats().uses == 2);

    inventory::Turret cannon = *catalog.find<inventory::Turret>("cannon");
    CHECK(cannon.setSpell(2, mend));
    const auto savedTurret = saves::saveItem(cannon);
    CHECK(savedTurret.as<inventory::Turret>() && savedTurret.as<inventory::Turret>()->id == "cannon" && !savedTurret.as<inventory::Spell>());
    const auto turret = saves::loadItem(catalog, savedTurret);
    CHECK(turret && turret->turret() && turret->turret()->getSpells()[2]);
    CHECK(turret && turret->turret()->getSpells()[2]->getStats().uses == 2 && !turret->turret()->getSpells()[0]);

    // nothing in it, and a definition that was removed
    CHECK(!saves::loadItem(catalog, {}));
    CHECK(!saves::loadItem(catalog, {items::SpellSave{.id = "gone"}}));
}
