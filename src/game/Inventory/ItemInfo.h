#ifndef METEORSHIP_ITEMINFO_H
#define METEORSHIP_ITEMINFO_H

// What an item's card says (hovering a slot in the inventory, or standing next to one
// lying in space): its name, what kind of thing it is, a line about it, and every stat
// it sets, as text. Only the words and numbers; screens::ItemCard lays them out.

#include <string>
#include <vector>

namespace ms::inventory {
    class Item;
    class Spell;
    class Turret;

    struct StatLine {
        std::string label; // "Damage"
        std::string value; // "12", "+0.05 s"
    };

    struct ItemInfo {
        std::string name;
        std::string kind;        // "Projectile", "Modifier", "Turret"...
        std::string description; // the file's "description", else what its kind does
        std::vector<StatLine> stats;

        // the value of the stat called `label`, or nullptr
        [[nodiscard]] const std::string* stat(const std::string& label) const;
    };

    // Every stat the spell sets. Modifiers and multicasts change the spells after them,
    // so their numbers are shown as changes ("+10"); so are cast delay, recharge time
    // and spread, which add to the turret's.
    [[nodiscard]] ItemInfo describe(const Spell& spell);
    // its stats, and how it is doing now: mana, and the recharge when it is recharging
    [[nodiscard]] ItemInfo describe(const Turret& turret);
    [[nodiscard]] ItemInfo describe(const Item& item); // as the one it is

    // 12 -> "12", 0.05 -> "0.05", 2.50 -> "2.5"
    [[nodiscard]] std::string formatNumber(float value);
    // with a sign: "+12", "-0.05", "0"
    [[nodiscard]] std::string formatSigned(float value);
}

#endif //METEORSHIP_ITEMINFO_H
