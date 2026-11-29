#ifndef METEORSHIP_INVENTORY_H
#define METEORSHIP_INVENTORY_H

// The player's spells and turret mounts, and moving items between their slots.
// This is only the model: ui::InventoryPanel draws it and turns clicks into
// clickSlot calls. getVersion() changes with every edit, so views can tell when
// to refresh without comparing contents.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>

#include "Spell.h"
#include "Turret.h"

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

    enum class SlotClickAction {
        Empty,
        Selected,
        SelectionCleared,
        Moved,
        Swapped,
        Rejected
    };

    struct SlotClickResult {
        SlotClickAction action;
        std::string message;
    };

    class Inventory {
        std::vector<std::optional<Spell>> spells;
        std::vector<std::optional<Turret>> turrets;
        std::optional<SlotAddress> selectedSlot;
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

        bool moveOrSwap(const SlotAddress& source, const SlotAddress& destination);

    public:
        // every spell slot and turret mount, to put back with restoreLoadout when a run starts
        struct Loadout {
            std::vector<std::optional<Spell>> spells;
            std::vector<std::optional<Turret>> turrets;
        };

        explicit Inventory(std::size_t spellSlotCount = DefaultSpellSlotCount,
                           std::size_t turretMountCount = DefaultTurretMountCount);

        [[nodiscard]] std::uint64_t getVersion() const { return editVersion; }

        [[nodiscard]] std::size_t spellSlotCount() const { return spells.size(); }
        [[nodiscard]] std::size_t turretMountCount() const { return turrets.size(); }
        [[nodiscard]] std::size_t turretSpellSlotCount(std::size_t turretIndex) const;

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
        std::optional<std::size_t> addTurretSpellSlot(std::size_t turretIndex);
        bool removeTurretSpellSlot(std::size_t turretIndex, std::size_t slotIndex);
        bool resizeTurretSpellSlots(std::size_t turretIndex, std::size_t count);
        bool clear(const SlotAddress& address);

        [[nodiscard]] bool hasItem(const SlotAddress& address) const;
        // false for turret spell slots past the turret's slot count (or on an empty mount)
        [[nodiscard]] bool slotExists(const SlotAddress& address) const;
        [[nodiscard]] std::optional<std::string> itemName(const SlotAddress& address) const;
        [[nodiscard]] const sf::Sprite* itemIcon(const SlotAddress& address) const;
        // uses left of the spell in the slot; nullopt for unlimited or no spell
        [[nodiscard]] std::optional<int> usesLeft(const SlotAddress& address) const;
        [[nodiscard]] const std::optional<SlotAddress>& selectedAddress() const { return selectedSlot; }

        // the click-to-select, click-to-move interaction
        SlotClickResult clickSlot(const SlotAddress& address);

        [[nodiscard]] Loadout saveLoadout() const { return {spells, turrets}; }
        void restoreLoadout(const Loadout& loadout);
        [[nodiscard]] bool hasFreeSpellSlot() const;
        [[nodiscard]] bool hasFreeTurretMount() const;
    };
}

#endif //METEORSHIP_INVENTORY_H
