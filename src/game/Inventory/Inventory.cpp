#include "game/Inventory/Inventory.h"

#include <algorithm>
#include <format>
#include <utility>

#include "game/Items/ItemType.h"

namespace ms::inventory {
    namespace {
        PerItemKind<std::size_t> shipSlots() {
            PerItemKind<std::size_t> counts;
            for (const auto kind : AllItemKinds) counts[kind] = items::infoOf(kind).slots;
            return counts;
        }

        // a kind without slots: the ship holds as many as it gets, one after the other
        bool isList(const ItemKind kind) { return items::infoOf(kind).slots == 0; }

        // the first empty slot; nullopt when all are full
        template<typename T>
        std::optional<std::size_t> firstFree(const std::vector<std::optional<T>>& slots) {
            const auto free = std::ranges::find_if(slots, [](const auto& slot) { return !slot.has_value(); });
            if (free == slots.end()) return std::nullopt;
            return static_cast<std::size_t>(free - slots.begin());
        }
    }

    Inventory::Inventory() : Inventory(shipSlots()) {}

    Inventory::Inventory(const PerItemKind<std::size_t>& slotCounts) {
        ItemTypes::forEach([&]<typename T>() { row<T>().resize(slotCounts[kindOf<T>]); });
    }

    void Inventory::resetDeckFor(const SlotAddress& address) {
        if (!address.mount) return;
        if (auto* turret = turretAt(*address.mount)) turret->resetDeck();
    }

    // ---- any kind ----

    std::size_t Inventory::slotCount(const ItemKind kind) const {
        std::size_t count = 0;
        ItemTypes::forEach([&]<typename T>() {
            if (kindOf<T> == kind) count = row<T>().size();
        });
        return count;
    }

    std::optional<SlotAddress> Inventory::store(Item item) {
        if (whyNot(item)) return std::nullopt;
        const auto kind = item.kind();
        return std::move(item).visit([&]<typename T>(T&& held) {
            auto& slots = row<T>();
            const auto free = firstFree(slots);
            const auto index = free.value_or(slots.size());
            if (free) slots[index] = std::move(held);
            else slots.emplace_back(std::move(held));
            changed();
            return std::optional(SlotAddress{kind, index});
        });
    }

    std::optional<Refusal> Inventory::whyNot(const Item& item) const {
        const auto& name = item.getName();
        if (!takesAnother(item.kind(), item.getId())) {
            const auto message = "You already have " + name + ".";
            return Refusal{.message = message, .prompt = message, .button = "OWNED"};
        }
        if (isList(item.kind())) return std::nullopt;
        const bool room = item.visit([this]<typename T>(const T&) { return firstFree(row<T>()).has_value(); });
        if (room) return std::nullopt;
        const auto& info = items::infoOf(item.kind());
        return Refusal{.message = std::vformat(info.noRoom, std::make_format_args(name)),
                       .prompt = "No room for " + name + " - throw something out",
                       .button = std::string(info.noRoomButton)};
    }

    bool Inventory::has(const ItemKind kind, const std::string_view id) const {
        bool found = false;
        ItemTypes::forEach([&]<typename T>() {
            if (kindOf<T> != kind) return;
            found = std::ranges::any_of(row<T>(), [id](const auto& slot) { return slot && slot->getId() == id; });
        });
        return found;
    }

    bool Inventory::takesAnother(const ItemKind kind, const std::string_view id) const {
        return !items::infoOf(kind).oneOfEach || !has(kind, id);
    }

    bool Inventory::put(const SlotAddress& address, Item item) {
        const bool done = std::move(item).visit([&]<typename T>(T&& held) {
            if (auto* slot = slotAt<T>(address)) {
                *slot = std::move(held);
                return true;
            }
            if (address.kind != kindOf<T> || address.mount || !isList(address.kind)) return false;
            row<T>().emplace_back(std::move(held));
            return true;
        });
        if (!done) return false;
        resetDeckFor(address);
        changed();
        return true;
    }

    std::optional<Item> Inventory::take(const SlotAddress& address) {
        std::optional<Item> taken;
        ItemTypes::forEach([&]<typename T>() {
            auto* slot = slotAt<T>(address);
            if (!slot || !*slot) return;
            taken = std::move(**slot);
            slot->reset();
            if (isList(address.kind)) row<T>().erase(row<T>().begin() + static_cast<std::ptrdiff_t>(address.index));
        });
        if (!taken) return std::nullopt;
        resetDeckFor(address);
        changed();
        return taken;
    }

    void Inventory::clear() {
        ItemTypes::forEach([&]<typename T>() {
            if (isList(kindOf<T>)) row<T>().clear();
            else std::ranges::fill(row<T>(), std::nullopt);
        });
        changed();
    }

    bool Inventory::hasItem(const SlotAddress& address) const {
        return withItem(address, [](const auto&) { return true; }, false);
    }

    bool Inventory::slotExists(const SlotAddress& address) const {
        bool exists = false;
        ItemTypes::forEach([&]<typename T>() { exists = exists || slotAt<T>(address) != nullptr; });
        return exists;
    }

    std::optional<std::string> Inventory::itemName(const SlotAddress& address) const {
        return withItem(address, [](const auto& item) { return std::optional<std::string>(item.getName()); },
                        std::optional<std::string>{});
    }

    std::string Inventory::moveRefusal(const SlotAddress& source, const SlotAddress& destination) const {
        if (!hasItem(source)) return "There is nothing to move.";
        if (!slotExists(destination)) return "That slot is not available.";
        if (source == destination) return "It is already there.";
        if (source.kind == destination.kind) return "";
        if (source.kind != ItemKind::Spell || destination.kind != ItemKind::Turret) {
            return std::string(items::infoOf(source.kind).wrongSlot);
        }
        // a spell onto a turret
        const auto* turret = turretAt(destination.index);
        if (!turret) return "There is no turret on that mount.";
        // onto its own turret: it is already in there
        if (source.mount == destination.index) return "It is already in " + turret->getName() + ".";
        if (!firstFreeTurretSpellSlot(destination.index)) return turret->getName() + " has no free spell slot.";
        return "";
    }

    MoveResult Inventory::moveItem(const SlotAddress& source, const SlotAddress& destination) {
        if (auto refusal = moveRefusal(source, destination); !refusal.empty()) {
            return {MoveAction::Rejected, std::move(refusal)};
        }
        const auto sourceName = itemName(source).value_or("item");

        // dropped on a turret: into its first free spell slot
        const bool intoTurret = source.kind != destination.kind;
        const auto target = intoTurret ? SlotAddress{source.kind, *firstFreeTurretSpellSlot(destination.index), destination.index}
                                       : destination;
        const auto targetName = itemName(target);
        ItemTypes::forEach([&]<typename T>() {
            if (auto* from = slotAt<T>(source)) from->swap(*slotAt<T>(target));
        });
        resetDeckFor(source);
        resetDeckFor(target);
        changed();
        if (intoTurret) return {MoveAction::Moved, "Put " + sourceName + " into " + turretAt(destination.index)->getName() + "."};
        if (targetName) return {MoveAction::Swapped, "Swapped " + sourceName + " and " + *targetName + "."};
        return {MoveAction::Moved, "Moved " + sourceName + "."};
    }

    // ---- turrets and the spells in them ----

    std::size_t Inventory::turretCapacity(const std::size_t mount) const {
        const auto* turret = turretAt(mount);
        return turret ? turret->capacity() : 0;
    }

    bool Inventory::toggleTurretTargetMode(const std::size_t mount) {
        auto* turret = turretAt(mount);
        if (!turret) return false;
        turret->toggleTargetMode();
        changed();
        return true;
    }

    std::optional<std::size_t> Inventory::firstFreeTurretSpellSlot(const std::size_t mount) const {
        const auto* turret = turretAt(mount);
        return turret ? firstFree(turret->spellOrder) : std::nullopt;
    }

    std::optional<int> Inventory::usesLeft(const SlotAddress& address) const {
        const auto* spell = spellAt(address);
        return spell ? spell->getStats().uses : std::nullopt;
    }
}
