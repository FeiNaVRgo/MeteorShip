#ifndef METEORSHIP_INVENTORY_H
#define METEORSHIP_INVENTORY_H

// The player's spells and turret mounts, and moving items between their slots.
// This is only the model: screens::Ui draws it (the loadout) and turns drag and drop into
// moveItem calls. getVersion() changes with every edit, so views can tell when
// to refresh without comparing contents.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>

#include "game/Inventory/Item.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

namespace ms::inventory {
    inline constexpr std::size_t DefaultSpellSlotCount = 12;
    inline constexpr std::size_t DefaultTurretMountCount = 4;

    enum class SlotCollection {
        SpellInventory,
        TurretMount,
        TurretSpell
    };

    struct SlotAddress {
        SlotCollection collection;
        std::size_t index;
        std::size_t turretIndex = 0;

        bool operator==(const SlotAddress&) const = default;

        [[nodiscard]] bool holdsSpell() const { return collection != SlotCollection::TurretMount; }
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

    class Inventory {
        std::vector<std::optional<Spell>> spells;
        std::vector<std::optional<Turret>> turrets;
        // bumped by every edit
        std::uint64_t editVersion = 0;

        void changed() { ++editVersion; }
        // a turret's deck is rebuilt when one of its spell slots changed
        void resetDeckFor(const SlotAddress& address);

        template<typename Self>
        auto* spellSlot(this Self& self, const SlotAddress& address) {
            using Slot = std::conditional_t<std::is_const_v<Self>, const std::optional<Spell>, std::optional<Spell>>;
            switch (address.collection) {
                case SlotCollection::SpellInventory:
                    return address.index < self.spells.size() ? &self.spells[address.index] : static_cast<Slot*>(nullptr);
                case SlotCollection::TurretSpell:
                    if (auto* turret = self.turretAt(address.turretIndex); turret && address.index < turret->spellOrder.size()) {
                        return &turret->spellOrder[address.index];
                    }
                    return static_cast<Slot*>(nullptr);
                case SlotCollection::TurretMount:
                    break;
            }
            return static_cast<Slot*>(nullptr);
        }

        template<typename Self>
        auto* turretSlot(this Self& self, const SlotAddress& address) {
            return address.collection == SlotCollection::TurretMount && address.index < self.turrets.size()
                ? &self.turrets[address.index]
                : nullptr;
        }

        // where a spell dropped on `destination` goes: the slot itself, or for a turret
        // mount, that turret's first free spell slot; nullopt when it can't go there
        [[nodiscard]] std::optional<SlotAddress> spellDestination(const SlotAddress& destination) const;
        // why moveItem would refuse, or empty when it wouldn't
        [[nodiscard]] std::string moveRefusal(const SlotAddress& source, const SlotAddress& destination) const;

    public:
        // every spell slot and turret mount, to put back with restoreLoadout when a run starts
        struct Loadout {
            std::vector<std::optional<Spell>> spells;
            std::vector<std::optional<Turret>> turrets;

            // the slots of the kind whose items are Ts
            template<ItemClass T, typename Self>
            [[nodiscard]] auto& of(this Self& self) {
                if constexpr (std::is_same_v<T, Spell>) {
                    return self.spells;
                } else {
                    static_assert(std::is_same_v<T, Turret>, "the inventory has no slots for this kind of item");
                    return self.turrets;
                }
            }
        };

        explicit Inventory(std::size_t spellSlotCount = DefaultSpellSlotCount,
                           std::size_t turretMountCount = DefaultTurretMountCount);

        [[nodiscard]] std::uint64_t getVersion() const { return editVersion; }

        [[nodiscard]] std::size_t spellSlotCount() const { return spells.size(); }
        [[nodiscard]] std::size_t turretMountCount() const { return turrets.size(); }
        [[nodiscard]] std::size_t turretCapacity(std::size_t turretIndex) const;

        // the turret on that mount, or nullptr
        template<typename Self>
        auto turretAt(this Self& self, const std::size_t turretIndex)
            -> std::conditional_t<std::is_const_v<Self>, const Turret*, Turret*> {
            return turretIndex < self.turrets.size() && self.turrets[turretIndex] ? &*self.turrets[turretIndex] : nullptr;
        }

        bool setSpell(const SlotAddress& address, Spell spell);
        bool setTurret(std::size_t turretIndex, Turret turret);
        bool toggleTurretTargetMode(std::size_t turretIndex);
        std::optional<SlotAddress> storeSpell(Spell spell);
        std::optional<SlotAddress> storeTurret(Turret turret);
        std::optional<Spell> takeSpell(const SlotAddress& address);
        std::optional<Turret> takeTurret(std::size_t turretIndex);
        bool clear(const SlotAddress& address);

        // ---- either kind ----
        // Puts it into the first free slot for its kind; nullopt, changing nothing, when there
        // is none (hasRoomFor).
        std::optional<SlotAddress> store(Item item);
        // the item out of the slot, leaving it empty; nullopt when it was
        std::optional<Item> take(const SlotAddress& address);
        [[nodiscard]] bool hasRoomFor(ItemKind kind) const;
        // calls f with the spell or the turret in the slot (or returns fallback when empty)
        template<typename F, typename R>
        R withItem(const SlotAddress& address, F&& f, R fallback) const {
            if (address.holdsSpell()) {
                const auto* slot = spellSlot(address);
                return slot && *slot ? f(**slot) : fallback;
            }
            const auto* slot = turretSlot(address);
            return slot && *slot ? f(**slot) : fallback;
        }

        [[nodiscard]] bool hasItem(const SlotAddress& address) const;
        // false for turret spell slots past the turret's slot count (or on an empty mount)
        [[nodiscard]] bool slotExists(const SlotAddress& address) const;
        [[nodiscard]] std::optional<std::string> itemName(const SlotAddress& address) const;
        [[nodiscard]] const sf::Sprite* itemIcon(const SlotAddress& address) const;
        // uses left of the spell in the slot; nullopt for unlimited or no spell
        [[nodiscard]] std::optional<int> usesLeft(const SlotAddress& address) const;
        // the spell in a spell slot, or nullptr
        [[nodiscard]] const Spell* spellAt(const SlotAddress& address) const;
        // the turret's first empty spell slot, or nullopt (no turret, or it is full)
        [[nodiscard]] std::optional<std::size_t> firstFreeTurretSpellSlot(std::size_t turretIndex) const;

        // Drag and drop: moves the item in `source` to `destination`, swapping with what is
        // there. Spells go to spell slots, or onto a turret mount (into its first free
        // spell slot); turrets go to turret mounts.
        MoveResult moveItem(const SlotAddress& source, const SlotAddress& destination);
        // whether moveItem would do anything, for highlighting drop targets
        [[nodiscard]] bool canMove(const SlotAddress& source, const SlotAddress& destination) const {
            return moveRefusal(source, destination).empty();
        }

        [[nodiscard]] Loadout saveLoadout() const { return {spells, turrets}; }
        void restoreLoadout(const Loadout& loadout);
    };
}

#endif //METEORSHIP_INVENTORY_H
