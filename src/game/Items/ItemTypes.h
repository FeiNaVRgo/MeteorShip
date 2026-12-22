#ifndef METEORSHIP_ITEMTYPES_H
#define METEORSHIP_ITEMTYPES_H

// Every kind's descriptor (ItemType.h), and what is asked of an item or a kind through them.
// A new kind's header is included here; one that lacks a piece doesn't compile, and says which.

#include <concepts>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "game/Content/Definitions.h"
#include "game/Inventory/Item.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/ItemKind.h"
#include "game/Items/ItemType.h"
#include "game/Items/Relic/RelicType.h"
#include "game/Items/Spell/SpellType.h"
#include "game/Items/Turret/TurretType.h"

namespace ms::ship {
    struct Trait; // Ship/Traits.h
}

namespace ms::items {
    using inventory::ItemClass;
    using inventory::ItemKind;
    using inventory::ItemTypes;

    template<typename T>
    using DefinitionOf = typename ItemType<T>::Definition;
    template<typename T>
    using SavedOf = typename ItemType<T>::Saved;

    // ---- what a descriptor may have ----
    template<typename T>
    concept HasTypes = std::is_enum_v<typename ItemType<T>::Types>;
    template<typename T>
    concept HoldsItems = requires(const T& item) { ItemType<T>::forEachInside(item, [](const auto&) {}); };
    template<typename T>
    concept HasTraits = requires(const T& item) {
        { ItemType<T>::traitOf(item) } -> std::convertible_to<std::shared_ptr<const ship::Trait>>;
    };

    // ---- what it must have ----
    namespace detail {
        template<typename T>
        concept Described = requires { sizeof(ItemType<T>); };
        template<typename T>
        concept HasInfo = requires { { ItemType<T>::info } -> std::convertible_to<KindInfo>; };
        // a kind with slots says what the player reads about them
        consteval bool saysItsSlots(const KindInfo& info) {
            return info.slots == 0 || (info.noRoom.contains("{}") && !info.noRoomButton.empty() && !info.wrongSlot.empty());
        }
        template<typename T>
        concept HasDefinition = std::derived_from<typename ItemType<T>::Definition, content::ItemDefinition> &&
                                requires(typename ItemType<T>::Definition definition) { { definition.item } -> std::same_as<T&>; };
        template<typename T>
        concept CanRead = requires(const Reader& file, content::ItemDefinition common, const content::LoadContext& context) {
            { ItemType<T>::read(file, std::move(common), context) } -> std::same_as<typename ItemType<T>::Definition>;
        };
        template<typename T>
        concept CanDescribe = requires(const T& item) { { ItemType<T>::describe(item) } -> std::same_as<inventory::ItemInfo>; };
        template<typename T>
        concept CanSave = requires(T& item, const typename ItemType<T>::Saved& saved, const content::Catalog& catalog) {
            { ItemType<T>::save(std::as_const(item)) } -> std::same_as<typename ItemType<T>::Saved>;
            { saved.id } -> std::convertible_to<std::string>;
            ItemType<T>::restore(item, saved, catalog);
        };

        template<typename T>
        consteval bool checkType() {
            static_assert(Described<T>, "this item class has no ItemType: include its header in game/Items/ItemTypes.h");
            if constexpr (Described<T>) {
                static_assert(HasInfo<T>, "its ItemType needs: static constexpr KindInfo info");
                if constexpr (HasInfo<T>) {
                    static_assert(saysItsSlots(ItemType<T>::info), "its KindInfo has slots, so it needs noRoom (with {} for the item), "
                                                                   "noRoomButton and wrongSlot");
                }
                static_assert(HasDefinition<T>, "its ItemType::Definition must be a content::ItemDefinition with the item as `item`");
                static_assert(CanRead<T>, "its ItemType needs: static Definition read(const Reader&, content::ItemDefinition, const content::LoadContext&)");
                static_assert(CanDescribe<T>, "its ItemType needs: static inventory::ItemInfo describe(const T&)");
                static_assert(CanSave<T>, "its ItemType needs: a Saved with an `id`, static Saved save(const T&), and "
                                          "static void restore(T&, const Saved&, const content::Catalog&)");
            }
            return true;
        }

        consteval bool checkTypes() {
            ItemTypes::forEach([]<typename T>() { (void)checkType<T>(); });
            return true;
        }
        static_assert(checkTypes());
    }

    // ---- by kind ----

    // calls f.template operator()<T>() for the class of that kind's items
    template<typename F>
    void forKind(const ItemKind kind, F&& f) {
        ItemTypes::forEach([&]<typename T>() {
            if (inventory::kindOf<T> == kind) f.template operator()<T>();
        });
    }

    // ---- of an item ----

    // What its card says. (Never of a temporary: the card's pictures are the item's own.)
    template<ItemClass T>
    [[nodiscard]] inventory::ItemInfo describe(const T& item) { return ItemType<T>::describe(item); }
    template<ItemClass T>
    inventory::ItemInfo describe(const T&& item) = delete;
    [[nodiscard]] inventory::ItemInfo describe(const inventory::Item& item);
    inventory::ItemInfo describe(const inventory::Item&& item) = delete;

    // how it looks by itself, for a slot that shows only that: its card's ItemInfo::look
    template<ItemClass T>
    [[nodiscard]] std::string_view lookOf(const T& item) {
        if constexpr (requires { ItemType<T>::lookOf(item); }) return ItemType<T>::lookOf(item);
        else return inventory::nameOf(inventory::kindOf<T>);
    }

    // by their definitions: the item, then every one in it
    template<ItemClass T>
    [[nodiscard]] std::vector<inventory::ItemRef> refsIn(const T& item) {
        std::vector<inventory::ItemRef> refs{{inventory::kindOf<T>, item.getId()}};
        if constexpr (HoldsItems<T>) {
            ItemType<T>::forEachInside(item, [&refs]<typename Inside>(const Inside& inside) { refs.append_range(refsIn(inside)); });
        }
        return refs;
    }
    [[nodiscard]] std::vector<inventory::ItemRef> refsIn(const inventory::Item& item);
}

#endif //METEORSHIP_ITEMTYPES_H
