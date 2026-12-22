#ifndef METEORSHIP_ITEMKIND_H
#define METEORSHIP_ITEMKIND_H

// What kinds of thing the player can carry, find, buy and unlock, and how one is named
// without having it: its kind and its definition's id. The shop, loot tables, unlocks and
// save files all go by these; the thing itself is an Item (game/Inventory/Item.h).
//
// A new kind: CUSTOM_ENTITIES.md, Adding a kind of item, step by step. In short: it goes in
// ItemKind (at the end: saved runs hold the number), its class in ItemTypes (Item.h), and its
// folder in game/Items has its descriptor: how it is read from its files, shown and saved
// (game/Items/ItemType.h says what goes in it). The build stops at what is missing
// (-Werror=switch, CMakeLists.txt; ItemTypes.h), and what else it needs,
// tests/ItemKindTests.cpp names: files, loot, colours.

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "engine/Core/Reflection.h"

namespace ms::inventory {
    enum class ItemKind { Spell, Turret, Relic };

    // in ItemKind's order
    inline constexpr auto AllItemKinds = engine::core::enumValues<ItemKind>;

    // "spell", "turret", "relic": as JSON files, Lua and save files (unlocked, discovered) write it
    [[nodiscard]] constexpr std::string_view nameOf(const ItemKind kind) { return engine::core::enumNameView(kind); }

    // "spells", "turrets", "relics": the kind's folder in assets/entities, and its list in a saved run, in
    // a pilot's loadout and in the collection
    [[nodiscard]] inline std::string pluralOf(const ItemKind kind) { return std::string(nameOf(kind)) + "s"; }

    [[nodiscard]] constexpr std::optional<ItemKind> itemKindNamed(const std::string_view name) {
        for (const auto kind : AllItemKinds) {
            if (nameOf(kind) == name) return kind;
        }
        return std::nullopt;
    }

    // every kind, for a message: "spell or turret"; with quote "\"", "\"spell\" or \"turret\""
    [[nodiscard]] inline std::string itemKindList(const std::string_view quote = {}, const std::string_view last = " or ") {
        std::string list;
        for (const auto kind : AllItemKinds) {
            if (!list.empty()) list += kind == AllItemKinds.back() ? last : std::string_view(", ");
            list.append(quote).append(nameOf(kind)).append(quote);
        }
        return list;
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

    // the ids of the items a run starts with (a pilot's loadout), by kind
    using Kit = PerItemKind<std::vector<std::string>>;
}

#endif //METEORSHIP_ITEMKIND_H
