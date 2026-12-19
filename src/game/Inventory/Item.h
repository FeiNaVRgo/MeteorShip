#ifndef METEORSHIP_ITEM_H
#define METEORSHIP_ITEM_H

// A spell or a turret, for code that carries, shows or hands out either without caring
// which: pickups, the shop, loot, cards. It is the thing itself, with its uses left, its
// slots and its mana, not its definition (ItemRef names that).
//
//   Item item = *catalog.find({ItemKind::Turret, "repeater"});
//   item.getName();                          // what every item has
//   if (const auto* turret = item.turret()) ...
//   item.visit([](const auto& held) { ... }); // as the Spell or the Turret it is

#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include <SFML/Graphics/Sprite.hpp>

#include "game/Inventory/ItemKind.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

namespace ms::inventory {
    class Item {
        using Held = std::variant<Spell, Turret>; // in ItemKind's order
        static_assert(std::variant_size_v<Held> == AllItemKinds.size(), "every ItemKind needs its type here");
        static_assert(std::is_same_v<std::variant_alternative_t<static_cast<std::size_t>(ItemKind::Spell), Held>, Spell>);
        static_assert(std::is_same_v<std::variant_alternative_t<static_cast<std::size_t>(ItemKind::Turret), Held>, Turret>);

        Held held;

    public:
        Item(Spell spell) : held(std::move(spell)) {}    // NOLINT(google-explicit-constructor): a spell is an item
        Item(Turret turret) : held(std::move(turret)) {} // NOLINT(google-explicit-constructor): so is a turret

        [[nodiscard]] ItemKind kind() const { return static_cast<ItemKind>(held.index()); }
        [[nodiscard]] ItemRef ref() const { return {.kind = kind(), .id = getId()}; }

        // f(the Spell or Turret); from an Item that is moved, f may take it out
        template<typename Self, typename F>
        decltype(auto) visit(this Self&& self, F&& f) {
            return std::visit(std::forward<F>(f), std::forward<Self>(self).held);
        }

        // the spell or turret, or nullptr when it is the other
        [[nodiscard]] const Spell* spell() const { return std::get_if<Spell>(&held); }
        [[nodiscard]] const Turret* turret() const { return std::get_if<Turret>(&held); }

        // ---- what every item has ----
        [[nodiscard]] const std::string& getId() const {
            return visit([](const auto& item) -> const std::string& { return item.getId(); });
        }
        void setId(std::string id) {
            visit([&id](auto& item) { item.setId(std::move(id)); });
        }
        [[nodiscard]] const std::string& getName() const {
            return visit([](const auto& item) -> const std::string& { return item.getName(); });
        }
        // nullptr without one
        [[nodiscard]] const sf::Sprite* getIcon() const {
            return visit([](const auto& item) { return item.getIcon(); });
        }
    };
}

#endif //METEORSHIP_ITEM_H
