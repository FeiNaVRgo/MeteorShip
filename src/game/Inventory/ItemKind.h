#ifndef METEORSHIP_ITEMKIND_H
#define METEORSHIP_ITEMKIND_H

// What kinds of thing the player can carry, find, buy and unlock, and how one is named
// without having it: its kind and its definition's id. The shop, loot tables, unlocks and
// save files all go by these; the thing itself is an Item (game/Inventory/Item.h).
//
// A new kind: add it to ItemKind and AllItemKinds (at the end: saved runs hold the number)
// and give it a name here, then a type in Item's variant. The compiler points at every
// switch and visit that has to say something about it. Lua's unlocks.rule lists the kinds
// too (game/Saves/UnlockRegistry.h).

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace ms::inventory {
    enum class ItemKind { Spell, Turret };

    inline constexpr std::array AllItemKinds{ItemKind::Spell, ItemKind::Turret};

    // "spell", "turret": as JSON files, Lua and save files (unlocked, discovered) write it
    [[nodiscard]] constexpr std::string_view nameOf(const ItemKind kind) {
        switch (kind) {
            case ItemKind::Spell: return "spell";
            case ItemKind::Turret: return "turret";
        }
        return {};
    }

    [[nodiscard]] constexpr std::optional<ItemKind> itemKindNamed(const std::string_view name) {
        for (const auto kind : AllItemKinds) {
            if (nameOf(kind) == name) return kind;
        }
        return std::nullopt;
    }

    // an item by its definition
    struct ItemRef {
        ItemKind kind = ItemKind::Spell;
        std::string id;

        bool operator==(const ItemRef&) const = default;
    };

    // whether an item is allowed (what a save file has unlocked); an empty one allows everything
    using ItemFilter = std::function<bool(ItemKind kind, std::string_view id)>;

    // one T for every kind of item
    template<typename T>
    class PerItemKind {
        std::array<T, AllItemKinds.size()> values{};

    public:
        [[nodiscard]] T& operator[](const ItemKind kind) { return values[static_cast<std::size_t>(kind)]; }
        [[nodiscard]] const T& operator[](const ItemKind kind) const { return values[static_cast<std::size_t>(kind)]; }
    };
}

#endif //METEORSHIP_ITEMKIND_H
