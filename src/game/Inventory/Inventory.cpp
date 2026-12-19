#include "game/Inventory/Inventory.h"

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

    std::size_t Inventory::turretCapacity(const std::size_t turretIndex) const {
        const auto* turret = turretAt(turretIndex);
        return turret ? turret->capacity() : 0;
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

        // which store a kind of item goes to
        struct Storing {
            Inventory& inventory;
            std::optional<SlotAddress> operator()(Spell&& spell) const { return inventory.storeSpell(std::move(spell)); }
            std::optional<SlotAddress> operator()(Turret&& turret) const { return inventory.storeTurret(std::move(turret)); }
        };
    }

    std::optional<SlotAddress> Inventory::store(Item item) { return std::move(item).visit(Storing{*this}); }

    std::optional<Item> Inventory::take(const SlotAddress& address) {
        const auto asItem = [](auto taken) { return taken ? std::optional<Item>(std::move(*taken)) : std::nullopt; };
        return address.holdsSpell() ? asItem(takeSpell(address)) : asItem(takeTurret(address.index));
    }

    bool Inventory::hasRoomFor(const ItemKind kind) const {
        const auto anyFree = [](const auto& slots) {
            return std::ranges::any_of(slots, [](const auto& slot) { return !slot.has_value(); });
        };
        switch (kind) {
            case ItemKind::Spell: return anyFree(spells);
            case ItemKind::Turret: return anyFree(turrets);
        }
        return false;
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
        changed();
        return removed;
    }

    std::optional<Turret> Inventory::takeTurret(const std::size_t turretIndex) {
        auto* slot = turretSlot({SlotCollection::TurretMount, turretIndex});
        if (!slot || !*slot) return std::nullopt;
        auto removed = std::move(**slot);
        slot->reset();
        changed();
        return removed;
    }

    bool Inventory::clear(const SlotAddress& address) {
        const auto empty = [](auto* slot) {
            if (!slot || !*slot) return false;
            slot->reset();
            return true;
        };
        if (!(address.holdsSpell() ? empty(spellSlot(address)) : empty(turretSlot(address)))) return false;
        resetDeckFor(address);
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

    const Spell* Inventory::spellAt(const SlotAddress& address) const {
        const auto* slot = spellSlot(address);
        return slot && *slot ? &**slot : nullptr;
    }

    std::optional<std::size_t> Inventory::firstFreeTurretSpellSlot(const std::size_t turretIndex) const {
        const auto* turret = turretAt(turretIndex);
        if (!turret) return std::nullopt;
        const auto& slots = turret->spellOrder;
        const auto free = std::ranges::find_if(slots, [](const auto& slot) { return !slot.has_value(); });
        if (free == slots.end()) return std::nullopt;
        return static_cast<std::size_t>(free - slots.begin());
    }

    std::optional<SlotAddress> Inventory::spellDestination(const SlotAddress& destination) const {
        if (destination.holdsSpell()) {
            return slotExists(destination) ? std::optional(destination) : std::nullopt;
        }
        const auto free = firstFreeTurretSpellSlot(destination.index);
        if (!free) return std::nullopt;
        return SlotAddress{SlotCollection::TurretSpell, *free, destination.index};
    }

    std::string Inventory::moveRefusal(const SlotAddress& source, const SlotAddress& destination) const {
        if (!hasItem(source)) return "There is nothing to move.";
        if (!slotExists(destination)) return "That slot is not available.";
        if (source == destination) return "It is already there.";
        if (!source.holdsSpell()) {
            return destination.collection == SlotCollection::TurretMount ? "" : "Turrets go on turret mounts.";
        }
        if (destination.collection == SlotCollection::TurretMount) {
            const auto* turret = turretAt(destination.index);
            if (!turret) return "There is no turret on that mount.";
            // onto its own turret: it is already in there
            if (source.collection == SlotCollection::TurretSpell && source.turretIndex == destination.index) {
                return "It is already in " + turret->getName() + ".";
            }
            if (!firstFreeTurretSpellSlot(destination.index)) return turret->getName() + " has no free spell slot.";
        }
        return "";
    }

    MoveResult Inventory::moveItem(const SlotAddress& source, const SlotAddress& destination) {
        if (auto refusal = moveRefusal(source, destination); !refusal.empty()) {
            return {MoveAction::Rejected, std::move(refusal)};
        }
        const auto sourceName = itemName(source).value_or("item");

        if (!source.holdsSpell()) {
            const auto destinationName = itemName(destination);
            turretSlot(source)->swap(*turretSlot(destination));
            changed();
            if (destinationName) return {MoveAction::Swapped, "Swapped " + sourceName + " and " + *destinationName + "."};
            return {MoveAction::Moved, "Moved " + sourceName + "."};
        }

        // dropped on a turret: into its first free spell slot
        const auto target = *spellDestination(destination);
        const auto destinationName = itemName(target);
        spellSlot(source)->swap(*spellSlot(target));
        resetDeckFor(source);
        resetDeckFor(target);
        changed();
        if (destination.collection == SlotCollection::TurretMount) {
            return {MoveAction::Moved, "Put " + sourceName + " into " + turretAt(destination.index)->getName() + "."};
        }
        if (destinationName) return {MoveAction::Swapped, "Swapped " + sourceName + " and " + *destinationName + "."};
        return {MoveAction::Moved, "Moved " + sourceName + "."};
    }

    void Inventory::restoreLoadout(const Loadout& loadout) {
        if (loadout.spells.size() != spells.size() || loadout.turrets.size() != turrets.size()) {
            throw std::invalid_argument("Inventory::restoreLoadout: the loadout has a different number of slots");
        }
        spells = loadout.spells;
        turrets = loadout.turrets;
        changed();
    }
}
