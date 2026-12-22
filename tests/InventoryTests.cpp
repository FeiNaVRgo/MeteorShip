// The inventory's drag and drop rules (Inventory::moveItem), and what an item's card
// says about it (items::describe).

#include <filesystem>
#include <optional>
#include <string>

#include <boost/json.hpp>

#include "TestFramework.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Payload.h"
#include "game/Items/ItemTypes.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/FileIO.h"

using namespace ms;
using inventory::ItemKind;
using inventory::MoveAction;
using inventory::SlotAddress;

namespace {
    inventory::Spell bolt(const std::string& name = "Bolt") {
        return inventory::Spell{name, inventory::Projectile{inventory::ProjectileStats{.damage = 3.f, .lifeTime = 1.f}}};
    }

    inventory::Turret turret(const std::string& name, const std::size_t capacity) {
        return inventory::Turret{name, std::nullopt, {.capacity = capacity}};
    }

    SlotAddress spellSlot(const std::size_t index) { return {ItemKind::Spell, index}; }
    SlotAddress mount(const std::size_t index) { return {ItemKind::Turret, index}; }
    SlotAddress turretSpell(const std::size_t turretIndex, const std::size_t index) { return {ItemKind::Spell, index, turretIndex}; }

    // an inventory with so many spell slots and turret mounts
    inventory::Inventory slots(const std::size_t spells, const std::size_t mounts) {
        inventory::PerItemKind<std::size_t> counts;
        counts[ItemKind::Spell] = spells;
        counts[ItemKind::Turret] = mounts;
        return inventory::Inventory{counts};
    }
}

TEST(dragging_a_spell_to_an_empty_slot_moves_it) {
    auto inventory = slots(4, 2);
    inventory.put(spellSlot(0), bolt());
    const auto result = inventory.moveItem(spellSlot(0), spellSlot(2));
    CHECK(result.action == MoveAction::Moved);
    CHECK(!inventory.hasItem(spellSlot(0)));
    CHECK(inventory.itemName(spellSlot(2)) == std::optional<std::string>("Bolt"));
}

TEST(dragging_onto_a_full_slot_swaps_the_items) {
    auto inventory = slots(4, 2);
    inventory.put(spellSlot(0), bolt("A"));
    inventory.put(spellSlot(1), bolt("B"));
    CHECK(inventory.moveItem(spellSlot(0), spellSlot(1)).action == MoveAction::Swapped);
    CHECK(inventory.itemName(spellSlot(0)) == std::optional<std::string>("B"));
    CHECK(inventory.itemName(spellSlot(1)) == std::optional<std::string>("A"));
}

TEST(spells_move_between_the_inventory_and_turrets) {
    auto inventory = slots(4, 2);
    inventory.put(mount(0), turret("Gun", 2));
    inventory.put(spellSlot(0), bolt());
    CHECK(inventory.moveItem(spellSlot(0), turretSpell(0, 1)).action == MoveAction::Moved);
    CHECK(inventory.hasItem(turretSpell(0, 1)));
    CHECK(inventory.moveItem(turretSpell(0, 1), spellSlot(3)).action == MoveAction::Moved);
    CHECK(inventory.hasItem(spellSlot(3)));
}

TEST(a_spell_dropped_on_a_turret_goes_into_its_first_free_slot) {
    auto inventory = slots(4, 2);
    inventory.put(mount(0), turret("Gun", 3));
    inventory.put(turretSpell(0, 0), bolt("Loaded"));
    inventory.put(spellSlot(0), bolt("New"));
    CHECK(inventory.canMove(spellSlot(0), mount(0)));
    const auto result = inventory.moveItem(spellSlot(0), mount(0));
    CHECK(result.action == MoveAction::Moved);
    CHECK(result.message == "Put New into Gun.");
    CHECK(inventory.itemName(turretSpell(0, 1)) == std::optional<std::string>("New"));
    CHECK(inventory.itemName(turretSpell(0, 0)) == std::optional<std::string>("Loaded"));
}

TEST(a_full_or_missing_turret_refuses_a_dropped_spell) {
    auto inventory = slots(4, 2);
    inventory.put(mount(0), turret("Gun", 1));
    inventory.put(turretSpell(0, 0), bolt("Loaded"));
    inventory.put(spellSlot(0), bolt());
    CHECK(!inventory.canMove(spellSlot(0), mount(0)));
    CHECK(inventory.moveItem(spellSlot(0), mount(0)).message == "Gun has no free spell slot.");
    CHECK(!inventory.canMove(spellSlot(0), mount(1))); // nothing mounted there
    // its own turret: already in there
    CHECK(!inventory.canMove(turretSpell(0, 0), mount(0)));
    CHECK(inventory.hasItem(spellSlot(0)));
}

TEST(turrets_only_go_on_turret_mounts) {
    auto inventory = slots(4, 2);
    inventory.put(mount(0), turret("Gun", 1));
    CHECK(!inventory.canMove(mount(0), spellSlot(0)));
    CHECK(inventory.moveItem(mount(0), spellSlot(0)).action == MoveAction::Rejected);
    CHECK(inventory.moveItem(mount(0), mount(1)).action == MoveAction::Moved);
    CHECK(inventory.turretAt(1) != nullptr);
    CHECK(inventory.turretAt(0) == nullptr);
}

TEST(swapping_turrets_takes_their_spells_along) {
    auto inventory = slots(4, 2);
    inventory.put(mount(0), turret("Gun", 1));
    inventory.put(mount(1), turret("Cannon", 2));
    inventory.put(turretSpell(0, 0), bolt("GunSpell"));
    CHECK(inventory.moveItem(mount(0), mount(1)).action == MoveAction::Swapped);
    CHECK(inventory.turretAt(0)->getName() == "Cannon");
    CHECK(inventory.itemName(turretSpell(1, 0)) == std::optional<std::string>("GunSpell"));
    CHECK(inventory.turretCapacity(0) == 2);
}

TEST(moving_nothing_or_to_a_missing_slot_is_refused) {
    auto inventory = slots(4, 2);
    inventory.put(spellSlot(0), bolt());
    CHECK(!inventory.canMove(spellSlot(1), spellSlot(2))); // empty source
    CHECK(!inventory.canMove(spellSlot(0), spellSlot(0)));
    CHECK(!inventory.canMove(spellSlot(0), spellSlot(9)));
    CHECK(!inventory.canMove(spellSlot(0), turretSpell(0, 0))); // no turret there
    const auto version = inventory.getVersion();
    CHECK(inventory.moveItem(spellSlot(0), spellSlot(9)).action == MoveAction::Rejected);
    CHECK(inventory.getVersion() == version);
}

TEST(a_thrown_item_comes_back_as_it_was) {
    // throwing takes the item out whole; picking it up stores that same item again
    auto inventory = slots(2, 1);
    auto gun = turret("Gun", 2);
    gun.setSpell(1, bolt("Inside"));
    inventory.put(mount(0), std::move(gun));
    auto thrown = inventory.take(mount(0));
    CHECK(thrown.has_value());
    CHECK(inventory.turretAt(0) == nullptr);
    CHECK(inventory.store(*thrown).has_value());
    CHECK(inventory.itemName(turretSpell(0, 1)) == std::optional<std::string>("Inside"));

    inventory.put(spellSlot(0), inventory::Spell{"Limited", inventory::Projectile{{.uses = 2, .lifeTime = 1.f}}});
    auto spell = inventory.take(spellSlot(0));
    CHECK(spell && spell->spell() && spell->spell()->getStats().uses == 2);
}

TEST(numbers_on_cards_drop_trailing_zeros) {
    CHECK(inventory::formatNumber(12.f) == "12");
    CHECK(inventory::formatNumber(2.5f) == "2.5");
    CHECK(inventory::formatNumber(0.05f) == "0.05");
    CHECK(inventory::formatNumber(-0.001f) == "0");
    CHECK(inventory::formatSigned(3.f) == "+3");
    CHECK(inventory::formatSigned(-0.1f) == "-0.1");
    CHECK(inventory::formatSigned(0.f) == "0");
}

TEST(a_projectile_card_shows_its_own_numbers) {
    const inventory::Spell spell{"Spark", inventory::Projectile{inventory::ProjectileStats{
        .uses = 5, .manaDrain = 10.f, .castDelay = 0.05f, .speed = 500.f, .damage = 3.f,
        .damageType = combat::DamageType::Fire, .lifeTime = 1.5f, .Piercing = true}}};
    const auto info = items::describe(spell);
    CHECK(info.name == "Spark");
    CHECK(info.kind == "Projectile");
    CHECK(!info.description.empty());
    CHECK(info.stat("Uses") && *info.stat("Uses") == "5");
    CHECK(info.stat("Mana drain") && *info.stat("Mana drain") == "10");
    CHECK(info.stat("Damage") && *info.stat("Damage") == "3");
    CHECK(info.stat("Damage type") && *info.stat("Damage type") == "Fire");
    CHECK(info.stat("Cast delay") && *info.stat("Cast delay") == "+0.05 s");
    CHECK(info.stat("Lifetime") && *info.stat("Lifetime") == "1.5 s");
    CHECK(info.stat("Piercing") != nullptr);
    CHECK(info.stat("Radius") == nullptr); // not set, not shown
    CHECK(info.stat("Explosion radius") == nullptr);
}

TEST(a_modifier_card_shows_changes) {
    inventory::Spell spell{"Heavy", inventory::ProjectileModifier{{}, inventory::ProjectileStats{
        .speed = -100.f, .damage = 10.f}}};
    spell.setDescription("Slower, harder hits.");
    const auto info = items::describe(spell);
    CHECK(info.kind == "Modifier");
    CHECK(info.description == "Slower, harder hits.");
    CHECK(info.stat("Damage") && *info.stat("Damage") == "+10");
    CHECK(info.stat("Speed") && *info.stat("Speed") == "-100");
}

TEST(multicast_and_trigger_cards_say_what_they_do) {
    const inventory::Spell multicast{"Triple", inventory::Multicast{
        3, inventory::SpellFormation{inventory::FormationType::Spread, 30.f}}};
    const auto multi = items::describe(multicast);
    CHECK(multi.kind == "Multicast");
    CHECK(multi.stat("Draws") && *multi.stat("Draws") == "3");
    CHECK(multi.stat("Formation") && multi.stat("Formation")->starts_with("Spread 30"));

    const inventory::Spell trigger{"Add Timer", inventory::Other{{}, inventory::TriggerType::Timer}};
    const auto info = items::describe(trigger);
    CHECK(info.kind == "Trigger");
    CHECK(info.stat("Adds trigger") && *info.stat("Adds trigger") == "On timer");
}

TEST(a_turret_card_shows_every_stat_and_its_mana) {
    inventory::Turret gun{"Repeater", std::nullopt,
                          {.shuffle = true, .spellsPerCast = 2, .castDelay = 0.04f, .rechargeTime = 0.5f,
                           .manaMax = 80.f, .manaChargeSpeed = 25.f, .capacity = 4, .spread = 4.f}};
    const auto info = items::describe(gun);
    CHECK(info.kind == "Turret");
    CHECK(info.stat("Shuffle") && *info.stat("Shuffle") == "Yes");
    CHECK(info.stat("Spells/cast") && *info.stat("Spells/cast") == "2");
    CHECK(info.stat("Cast delay") && *info.stat("Cast delay") == "0.04 s");
    CHECK(info.stat("Recharge time") && *info.stat("Recharge time") == "0.5 s");
    CHECK(info.stat("Mana max") && *info.stat("Mana max") == "80");
    CHECK(info.stat("Mana charge") && *info.stat("Mana charge") == "25/s");
    CHECK(info.stat("Capacity") && *info.stat("Capacity") == "4");
    CHECK(info.stat("Speed") && *info.stat("Speed") == "x1");
    CHECK(info.stat("Aim") && *info.stat("Aim") == "Automatic");
    CHECK(info.stat("Mana") && *info.stat("Mana") == "80 / 80");
    CHECK(info.stat("Recharging") == nullptr); // only while it is recharging
}

TEST(shipped_spells_and_turrets_have_card_descriptions) {
    engine::files::initDataRoot();
    for (const auto* category : {"spells", "turrets"}) {
        const auto folder = engine::files::dataPath("assets/entities") / category;
        int files = 0;
        for (const auto& entry : std::filesystem::directory_iterator(folder)) {
            if (entry.path().extension() != ".json") continue;
            ++files;
            const auto value = boost::json::parse(engine::files::readTextFile(entry.path(), "definition"));
            const auto* description = value.as_object().if_contains("description");
            const bool written = description && description->is_string() && !description->as_string().empty();
            if (!written) std::printf("  no description: %s\n", entry.path().string().c_str());
            CHECK(written);
        }
        CHECK(files > 0);
    }
}

TEST(a_spell_can_be_cast_by_itself_if_it_makes_a_shot) {
    inventory::ProjectileModifierHook hook;
    hook.onInit = [](inventory::ModifierContext&) {};
    const inventory::Spell bolt{"Bolt", inventory::Projectile{inventory::ProjectileStats{.damage = 7.f}, hook}, std::nullopt};
    const auto shot = inventory::shotOf(bolt);
    CHECK(shot && shot->finalStats.damage == 7.f && shot->modifierHooks.size() == 1 && shot->payload.empty());
    // a spell without a hook has none to run
    CHECK(inventory::shotOf(inventory::Spell{"Plain", inventory::Projectile{{}, {}}, std::nullopt})->modifierHooks.empty());
    // these make nothing without a spell after them
    CHECK(!inventory::shotOf(inventory::Spell{"Heavy", inventory::ProjectileModifier{}, std::nullopt}));
    CHECK(!inventory::shotOf(inventory::Spell{"Twin", inventory::Multicast{2}, std::nullopt}));
    CHECK(!inventory::shotOf(inventory::Spell{"Add Trigger", inventory::Other{{}, inventory::TriggerType::Collision}, std::nullopt}));
}
