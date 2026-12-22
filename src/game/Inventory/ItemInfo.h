#ifndef METEORSHIP_ITEMINFO_H
#define METEORSHIP_ITEMINFO_H

// What an item's card says (hovering a slot in the inventory, or standing next to one
// lying in space): its name, what kind of thing it is, a line about it, every stat it sets, as
// text, and what is in it. Each kind's descriptor fills one in (items::describe,
// game/Items/ItemTypes.h); screens::Ui makes the card's model from it.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sf {
    class Sprite;
}

namespace ms::inventory {
    struct StatLine {
        std::string label; // "Damage"
        std::string value; // "12", "+0.05 s"
        bool better = false; // than the item is by itself (a linked relic's): in green
    };

    // a slot in an item (a turret's for a spell), and what is in it
    struct SlotInfo {
        bool full = false;
        std::string look;                 // ItemInfo::look of what is in it
        const sf::Sprite* icon = nullptr; // its picture, as ItemInfo::icon
    };

    // how good an item is among its kind, for a kind that says (relics)
    struct ItemQuality {
        std::string name; // "Rare"
        int rank = 1;     // from 1 for the plainest; shown as that many pips
    };

    struct ItemInfo {
        std::string name;
        std::string kind;        // "Projectile", "Static projectile", "Turret"...
        std::string label;       // what its card says under its name; empty: its look
        std::optional<ItemQuality> quality;
        // the look file's name for its colours (assets/screens/look.json): "projectile", with
        // "projectile-fill" behind it
        std::string look;
        std::string titleColor;  // the look file's name for its name's colour; empty: its look's
        std::string description; // the file's "description", else what its kind does
        std::vector<StatLine> stats;
        // the slots it has, in the order it uses them; nullopt for an item that holds nothing
        std::optional<std::vector<SlotInfo>> slots;
        // Its picture; nullptr without one. The item's own, not a copy: the screens know a
        // picture by its address, so it is good for as long as the item is there.
        const sf::Sprite* icon = nullptr;

        // the value of the stat called `label`, or nullptr
        [[nodiscard]] const std::string* stat(const std::string& label) const;
    };

    inline constexpr const char* Degrees = "°";

    // 12 -> "12", 0.05 -> "0.05", 2.50 -> "2.5"
    [[nodiscard]] std::string formatNumber(float value);
    // with a sign: "+12", "-0.05", "0"
    [[nodiscard]] std::string formatSigned(float value);
    // A description of something of that strength: the numbers it has in {} are multiplied by it, or
    // with a slash divided. "repairs {5} hull every {/30} s" at 1.5: "repairs 7.5 hull every 20 s".
    // nullopt when a {} holds no number.
    [[nodiscard]] std::optional<std::string> textAt(std::string_view text, float strength);
}

#endif //METEORSHIP_ITEMINFO_H
