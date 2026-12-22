#ifndef METEORSHIP_INVENTORY_H
#define METEORSHIP_INVENTORY_H

// What the player's ship carries: a row of slots for each kind of item (spells in the
// backpack, turrets on their mounts), and moving items between them. How many slots a kind
// has, or that it has none and is a list the ship only adds to, its descriptor says
// (items::KindInfo). A turret's own spell slots are slots too.
// This is only the model: screens::Ui draws it (the loadout) and turns drag and drop into
// moveItem calls. getVersion() changes with every edit, so views can tell when
// to refresh without comparing contents.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

#include "game/Inventory/Item.h"
#include "game/Inventory/ItemKind.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

namespace ms::inventory {
    struct SlotAddress {
        ItemKind kind = ItemKind::Spell; // of what the slot holds
        std::size_t index = 0;
        // for a slot in a turret: the mount the turret is on. Without it, one of the ship's own
        std::optional<std::size_t> mount;

        bool operator==(const SlotAddress&) const = default;
    };

    enum class MoveAction {
        Moved,   // into an empty slot (or a turret's first free spell slot)
        Swapped, // the two items changed places
        Rejected
    };

    struct MoveResult {
        MoveAction action;
        std::string message; // for the status line: "Moved Spark.", "Turrets go on turret mounts."
    };

    // Why the ship can't take an item, as the player reads it.
    struct Refusal {
        std::string message; // "No free turret mount for Repeater. Throw one out to make room."
        std::string prompt;  // shorter, over the item: "No room for Repeater - throw something out"
        std::string button;  // on the shop's button, in place of the price: "NO MOUNT"
    };

    class Inventory {
        template<typename... Ts>
        using Rows = std::tuple<std::vector<std::optional<Ts>>...>;
        ItemTypes::apply<Rows> rows; // the ship's own slots, for each kind; a list has no empty ones
        // bumped by every edit
        std::uint64_t editVersion = 0;

        void changed() { ++editVersion; }
        // a turret's deck is rebuilt when one of its spell slots changed
        void resetDeckFor(const SlotAddress& address);

        template<ItemClass T, typename Self>
        auto& row(this Self& self) { return std::get<ItemTypes::indexOf<T>>(self.rows); }

        // the slot there, when it is one for Ts; nullptr for another kind's, or none
        template<ItemClass T, typename Self>
        auto slotAt(this Self& self, const SlotAddress& address)
            -> std::conditional_t<std::is_const_v<Self>, const std::optional<T>*, std::optional<T>*> {
            if (address.kind != kindOf<T>) return nullptr;
            if (address.mount) {
                if constexpr (std::is_same_v<T, Spell>) {
                    if (auto* turret = self.turretAt(*address.mount); turret && address.index < turret->spellOrder.size()) {
                        return &turret->spellOrder[address.index];
                    }
                }
                return nullptr;
            }
            auto& slots = self.template row<T>();
            return address.index < slots.size() ? &slots[address.index] : nullptr;
        }

        template<ItemClass T, typename Self>
        auto itemAt(this Self& self, const SlotAddress& address)
            -> std::conditional_t<std::is_const_v<Self>, const T*, T*> {
            auto* slot = self.template slotAt<T>(address);
            return slot && *slot ? &**slot : nullptr;
        }

        // why moveItem would refuse, or empty when it wouldn't
        [[nodiscard]] std::string moveRefusal(const SlotAddress& source, const SlotAddress& destination) const;

    public:
        // as many slots for each kind as the ship has (items::KindInfo), all empty
        Inventory();
        // as many as this says
        explicit Inventory(const PerItemKind<std::size_t>& slotCounts);

        [[nodiscard]] std::uint64_t getVersion() const { return editVersion; }

        // ---- any kind ----
        // the ship's own slots of a kind (not those in turrets), empty ones too
        template<ItemClass T>
        [[nodiscard]] const std::vector<std::optional<T>>& slots() const { return row<T>(); }
        [[nodiscard]] std::size_t slotCount(ItemKind kind) const;

        // Puts it into the first free slot for its kind, or at the end of its list; nullopt,
        // changing nothing, when the ship can't take it (whyNot).
        std::optional<SlotAddress> store(Item item);
        // why store wouldn't take it; nullopt when it would
        [[nodiscard]] std::optional<Refusal> whyNot(const Item& item) const;
        // whether the ship has one, on it (not in a turret)
        [[nodiscard]] bool has(ItemKind kind, std::string_view id) const;
        // false for one it has already, of a kind it takes only one of each
        [[nodiscard]] bool takesAnother(ItemKind kind, std::string_view id) const;

        // Puts it into that slot, in place of what is there; past the end of a list, at its end.
        // False, changing nothing, when that isn't a slot for its kind.
        bool put(const SlotAddress& address, Item item);
        // the item out of the slot, leaving it empty (a list closes up); nullopt when it was
        std::optional<Item> take(const SlotAddress& address);
        // everything out, for a new run
        void clear();

        // calls f with the item in the slot, as the class it is (or returns fallback when empty)
        template<typename F, typename R>
        R withItem(const SlotAddress& address, F&& f, R fallback) const {
            ItemTypes::forEach([&]<typename T>() {
                if (const auto* item = itemAt<T>(address)) fallback = f(*item);
            });
            return fallback;
        }

        [[nodiscard]] bool hasItem(const SlotAddress& address) const;
        // false for turret spell slots past the turret's slot count (or on an empty mount)
        [[nodiscard]] bool slotExists(const SlotAddress& address) const;
        [[nodiscard]] std::optional<std::string> itemName(const SlotAddress& address) const;

        // Drag and drop: moves the item in `source` to `destination`, swapping with what is
        // there. An item goes to its own kind's slots; a spell also onto a turret mount (into
        // the turret's first free spell slot).
        MoveResult moveItem(const SlotAddress& source, const SlotAddress& destination);
        // whether moveItem would do anything, for highlighting drop targets
        [[nodiscard]] bool canMove(const SlotAddress& source, const SlotAddress& destination) const {
            return moveRefusal(source, destination).empty();
        }

        // ---- turrets and the spells in them ----
        // the turret on that mount, or nullptr
        template<typename Self>
        auto turretAt(this Self& self, const std::size_t mount) { return self.template itemAt<Turret>({ItemKind::Turret, mount}); }
        [[nodiscard]] std::size_t turretCapacity(std::size_t mount) const;
        bool toggleTurretTargetMode(std::size_t mount);
        // the turret's first empty spell slot, or nullopt (no turret, or it is full)
        [[nodiscard]] std::optional<std::size_t> firstFreeTurretSpellSlot(std::size_t mount) const;
        // the spell in a spell slot, or nullptr
        [[nodiscard]] const Spell* spellAt(const SlotAddress& address) const { return itemAt<Spell>(address); }
        // uses left of the spell in the slot; nullopt for unlimited or no spell
        [[nodiscard]] std::optional<int> usesLeft(const SlotAddress& address) const;
    };
}

#endif //METEORSHIP_INVENTORY_H
