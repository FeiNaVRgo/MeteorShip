#ifndef METEORSHIP_ITEM_H
#define METEORSHIP_ITEM_H

// An item of any kind (a spell, a turret, a relic), for code that carries, shows or hands one out
// without caring which: pickups, the shop, loot, cards. It is the thing itself, with its uses
// left, its slots and its mana, not its definition (ItemRef names that). What the game does
// with each kind, beyond what every item has here, is in its descriptor (game/Items).
//
//   Item item = *catalog.find({ItemKind::Turret, "repeater"});
//   item.getName();                          // what every item has
//   if (const auto* turret = item.turret()) ...
//   item.visit([](const auto& held) { ... }); // as the Spell or the Turret it is

#include <cstddef>
#include <string>
#include <utility>
#include <variant>

#include <SFML/Graphics/Sprite.hpp>

#include "engine/Core/Reflection.h"
#include "engine/Core/TypeList.h"
#include "game/Inventory/ItemKind.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "game/Items/Relic/Relic.h"

namespace ms::inventory {
    // The class of each kind's items, in ItemKind's order. Each has getId, setId, getName and
    // getIcon (nullptr without one).
    using ItemTypes = engine::core::TypeList<Spell, Turret, Relic>;

    template<typename T>
    concept ItemClass = ItemTypes::contains<T>;

    // the kind whose items are Ts
    template<ItemClass T>
    inline constexpr ItemKind kindOf = static_cast<ItemKind>(ItemTypes::indexOf<T>);

    namespace detail {
        // whether each class is called what its kind is
        consteval bool itemTypesFollowKinds() {
            bool same = ItemTypes::size == AllItemKinds.size();
            ItemTypes::forEach([&]<typename T>() {
                same = same && engine::core::enumIdentifier(kindOf<T>) == engine::core::typeIdentifier<T>();
            });
            return same;
        }
#if defined(__cpp_impl_reflection) // clangd can't count the kinds
        static_assert(itemTypesFollowKinds(), "ItemTypes must list a class for every ItemKind, of the same name and in the same order");
#endif
    }

    class Item {
        ItemTypes::apply<std::variant> held;

    public:
        template<ItemClass T>
        Item(T item) : held(std::move(item)) {} // NOLINT(google-explicit-constructor): a spell is an item

        [[nodiscard]] ItemKind kind() const { return static_cast<ItemKind>(held.index()); }
        [[nodiscard]] ItemRef ref() const { return {.kind = kind(), .id = getId()}; }

        // f(the Spell or Turret); from an Item that is moved, f may take it out
        template<typename Self, typename F>
        decltype(auto) visit(this Self&& self, F&& f) {
            return std::visit(std::forward<F>(f), std::forward<Self>(self).held);
        }

        // the item as a T, or nullptr when it is another kind's
        template<ItemClass T>
        [[nodiscard]] const T* as() const { return std::get_if<T>(&held); }
        [[nodiscard]] const Spell* spell() const { return as<Spell>(); }
        [[nodiscard]] const Turret* turret() const { return as<Turret>(); }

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
