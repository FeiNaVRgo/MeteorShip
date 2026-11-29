#include "Inventory.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace ms::inventory {
    Inventory::Inventory(const std::size_t spellSlotCount, const std::size_t turretMountCount)
        : spells(spellSlotCount), turrets(turretMountCount) {}

    void Inventory::resetDeckFor(const SlotAddress& address) {
        if (address.collection != SlotCollection::TurretSpell) return;
        if (auto* turret = turretAt(address.turretIndex)) turret->resetDeck();
    }

    std::size_t Inventory::turretSpellSlotCount(const std::size_t turretIndex) const {
        const auto* turret = turretAt(turretIndex);
        return turret ? turret->spellSlotCount() : 0;
    }

    bool Inventory::setSpell(const SlotAddress& address, Spell spell) {
        auto* slot = spellSlot(address);
        if (!slot) return false;
        *slot = std::move(spell);
        resetDeckFor(address);
        changed();
        return true;
    }

    bool Inventory::setTurret(const std::size_t turretIndex, Turret turret) {
        if (turretIndex >= turrets.size()) return false;
        turrets[turretIndex] = std::move(turret);
        changed();
        return true;
    }

    bool Inventory::toggleTurretTargetMode(const std::size_t turretIndex) {
        auto* turret = turretAt(turretIndex);
        if (!turret) return false;
        turret->toggleTargetMode();
        changed();
        return true;
    }

    namespace {
        // puts the item into the first empty slot; its index, or nullopt when all are full
        template<typename T>
        std::optional<std::size_t> storeInFirstFree(std::vector<std::optional<T>>& slots, T item) {
            const auto free = std::ranges::find_if(slots, [](const auto& slot) { return !slot.has_value(); });
            if (free == slots.end()) return std::nullopt;
            *free = std::move(item);
            return static_cast<std::size_t>(free - slots.begin());
        }
    }

    std::optional<SlotAddress> Inventory::storeSpell(Spell spell) {
        const auto index = storeInFirstFree(spells, std::move(spell));
        if (!index) return std::nullopt;
        changed();
        return SlotAddress{SlotCollection::SpellInventory, *index};
    }

    std::optional<SlotAddress> Inventory::storeTurret(Turret turret) {
        const auto index = storeInFirstFree(turrets, std::move(turret));
        if (!index) return std::nullopt;
        changed();
        return SlotAddress{SlotCollection::TurretMount, *index};
    }

    std::optional<Spell> Inventory::takeSpell(const SlotAddress& address) {
        auto* slot = spellSlot(address);
        if (!slot || !*slot) return std::nullopt;
        auto removed = std::move(**slot);
        slot->reset();
        resetDeckFor(address);
        if (selectedSlot == address) selectedSlot.reset();
        changed();
        return removed;
    }

    std::optional<Turret> Inventory::takeTurret(const std::size_t turretIndex) {
        auto* slot = turretSlot({SlotCollection::TurretMount, turretIndex});
        if (!slot || !*slot) return std::nullopt;
        auto removed = std::move(**slot);
        slot->reset();
        // the selection may point at the turret or at one of its spells
        if (selectedSlot &&
            ((selectedSlot->collection == SlotCollection::TurretMount && selectedSlot->index == turretIndex) ||
             (selectedSlot->collection == SlotCollection::TurretSpell && selectedSlot->turretIndex == turretIndex))) {
            selectedSlot.reset();
        }
        changed();
        return removed;
    }

    std::optional<std::size_t> Inventory::addTurretSpellSlot(const std::size_t turretIndex) {
        auto* turret = turretAt(turretIndex);
        if (!turret) return std::nullopt;
        const auto previousCount = turret->spellSlotCount();
        const auto addedSlot = turret->addSpellSlot();
        if (turret->spellSlotCount() == previousCount) return std::nullopt;
        changed();
        return addedSlot;
    }

    bool Inventory::removeTurretSpellSlot(const std::size_t turretIndex, const std::size_t slotIndex) {
        auto* turret = turretAt(turretIndex);
        if (!turret || !turret->removeSpellSlot(slotIndex)) return false;
        if (selectedSlot && selectedSlot->collection == SlotCollection::TurretSpell &&
            selectedSlot->turretIndex == turretIndex) {
            if (selectedSlot->index == slotIndex) selectedSlot.reset();
            else if (selectedSlot->index > slotIndex) --selectedSlot->index;
        }
        changed();
        return true;
    }

    bool Inventory::resizeTurretSpellSlots(const std::size_t turretIndex, const std::size_t count) {
        auto* turret = turretAt(turretIndex);
        if (!turret) return false;
        const auto oldCount = turret->spellSlotCount();
        if (!turret->resizeSpellSlots(count)) return false;
        if (selectedSlot && selectedSlot->collection == SlotCollection::TurretSpell &&
            selectedSlot->turretIndex == turretIndex && selectedSlot->index >= count && count < oldCount) {
            selectedSlot.reset();
        }
        changed();
        return true;
    }

    bool Inventory::moveOrSwap(const SlotAddress& source, const SlotAddress& destination) {
        if (source == destination || source.holdsSpell() != destination.holdsSpell()) return false;
        const auto swapSlots = [](auto* from, auto* to) {
            if (!from || !to || !*from) return false;
            from->swap(*to);
            return true;
        };
        if (source.holdsSpell()) {
            if (!swapSlots(spellSlot(source), spellSlot(destination))) return false;
            resetDeckFor(source);
            resetDeckFor(destination);
            return true;
        }
        return swapSlots(turretSlot(source), turretSlot(destination));
    }

    bool Inventory::clear(const SlotAddress& address) {
        const auto empty = [](auto* slot) {
            if (!slot || !*slot) return false;
            slot->reset();
            return true;
        };
        if (!(address.holdsSpell() ? empty(spellSlot(address)) : empty(turretSlot(address)))) return false;
        resetDeckFor(address);
        if (selectedSlot == address) selectedSlot.reset();
        changed();
        return true;
    }

    bool Inventory::hasItem(const SlotAddress& address) const {
        return withItem(address, [](const auto&) { return true; }, false);
    }

    bool Inventory::slotExists(const SlotAddress& address) const {
        return address.holdsSpell() ? spellSlot(address) != nullptr : turretSlot(address) != nullptr;
    }

    std::optional<std::string> Inventory::itemName(const SlotAddress& address) const {
        return withItem(address, [](const auto& item) { return std::optional<std::string>(item.getName()); },
                        std::optional<std::string>{});
    }

    const sf::Sprite* Inventory::itemIcon(const SlotAddress& address) const {
        return withItem(address, [](const auto& item) { return item.getIcon(); }, static_cast<const sf::Sprite*>(nullptr));
    }

    std::optional<int> Inventory::usesLeft(const SlotAddress& address) const {
        const auto* slot = spellSlot(address);
        return slot && *slot ? (*slot)->getStats().uses : std::nullopt;
    }

    SlotClickResult Inventory::clickSlot(const SlotAddress& address) {
        if (!slotExists(address)) return {SlotClickAction::Rejected, "That slot is not available."};

        if (!selectedSlot) {
            if (!hasItem(address)) return {SlotClickAction::Empty, "That slot is empty."};
            selectedSlot = address;
            changed();
            return {SlotClickAction::Selected, "Selected " + itemName(address).value_or("item") + "."};
        }

        if (*selectedSlot == address) {
            selectedSlot.reset();
            changed();
            return {SlotClickAction::SelectionCleared, "Selection cleared."};
        }

        const auto source = *selectedSlot;
        const auto sourceName = itemName(source).value_or("item");
        const auto destinationName = itemName(address);
        if (!moveOrSwap(source, address)) return {SlotClickAction::Rejected, "Those slots cannot exchange these items."};

        selectedSlot.reset();
        changed();
        if (destinationName) {
            return {SlotClickAction::Swapped, "Swapped " + sourceName + " and " + *destinationName + "."};
        }
        return {SlotClickAction::Moved, "Moved " + sourceName + "."};
    }

    void Inventory::restoreLoadout(const Loadout& loadout) {
        if (loadout.spells.size() != spells.size() || loadout.turrets.size() != turrets.size()) {
            throw std::invalid_argument("Inventory::restoreLoadout: the loadout has a different number of slots");
        }
        spells = loadout.spells;
        turrets = loadout.turrets;
        selectedSlot.reset();
        changed();
    }

    bool Inventory::hasFreeSpellSlot() const {
        return std::ranges::any_of(spells, [](const auto& slot) { return !slot.has_value(); });
    }

    bool Inventory::hasFreeTurretMount() const {
        return std::ranges::any_of(turrets, [](const auto& slot) { return !slot.has_value(); });
    }
}
