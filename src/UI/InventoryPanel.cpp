#include "InventoryPanel.h"

#include <algorithm>
#include <utility>

#include "UI/UINode.h"

namespace ms::ui {
    using inventory::SlotAddress;
    using inventory::SlotCollection;

    UINode& InventoryPanel::addLabel(std::string text, const sf::Vector2f position, const sf::Vector2f size) {
        auto& node = root->add(widgets::LabelWidget{.text = std::move(text)}, size);
        node.alignToParent(Alignment::TopLeft, position);
        return node;
    }

    UINode& InventoryPanel::addSlot(const SlotAddress& address, const sf::Vector2f position) {
        auto& node = root->add(widgets::InventorySlotWidget{}, {SlotSize, SlotSize});
        node.alignToParent(Alignment::TopLeft, position);
        auto* widget = node.getWidget<widgets::InventorySlotWidget>();
        widget->onClick = [this, address] {
            interactionPending = true;
            const auto result = inventory.clickSlot(address);
            if (statusLabel) statusLabel->text = result.message;
        };
        slots.push_back({address, &node, widget});
        return node;
    }

    void InventoryPanel::addTurretMount(const std::size_t turretIndex, const float x) {
        addSlot({SlotCollection::TurretMount, turretIndex}, {x, SlotRowY});

        // the A/M target mode toggle in the slot's bottom-right corner
        auto& toggle = root->add(
            widgets::ButtonWidget{.text = "A", .onClick = [this, turretIndex] {
                interactionPending = true;
                inventory.toggleTurretTargetMode(turretIndex);
            }},
            {ModeButtonSize, ModeButtonSize});
        toggle.alignToParent(Alignment::TopLeft,
                             {x + SlotSize - ModeButtonSize, SlotRowY + SlotSize - ModeButtonSize});
        modeToggles.push_back({turretIndex, &toggle, toggle.getWidget<widgets::ButtonWidget>()});

        // mana and recharge bars to the right of the slot
        auto& bars = root->add(widgets::TurretStatusWidget{}, {ManaBarWidth, SlotSize});
        bars.alignToParent(Alignment::TopLeft, {x + SlotSize + ManaBarGap, SlotRowY});
        statusBars.push_back({turretIndex, bars.getWidget<widgets::TurretStatusWidget>()});
    }

    void InventoryPanel::build(UINode& node) {
        root = &node;
        slots.clear();
        modeToggles.clear();
        statusBars.clear();
        shownVersion.reset();

        const auto turretCount = inventory.turretMountCount();
        const auto spellCount = inventory.spellSlotCount();
        const auto rowWidth = [](const std::size_t count, const float pitch) {
            return count == 0 ? 0.f : static_cast<float>(count) * pitch - Gap;
        };

        addLabel("TURRETS", {Margin, Margin}, {rowWidth(turretCount, TurretColumnPitch), HeaderHeight});
        addLabel("SPELLS", {0.f, Margin}, {rowWidth(spellCount, SlotSize + Gap), HeaderHeight})
            .alignToParent(Alignment::TopRight, {-Margin, Margin});

        for (std::size_t i = 0; i < turretCount; ++i) {
            addTurretMount(i, Margin + static_cast<float>(i) * TurretColumnPitch);
        }
        for (std::size_t i = 0; i < spellCount; ++i) {
            addSlot({SlotCollection::SpellInventory, i}, {0.f, SlotRowY})
                .alignToParent(Alignment::TopRight,
                               {-Margin - static_cast<float>(spellCount - i - 1) * (SlotSize + Gap), SlotRowY});
        }
        columnSlotCounts.assign(turretCount, 0);

        auto& status = addLabel("Click an item, then a destination slot.", {Margin, 0.f}, {StatusWidth, HeaderHeight});
        status.alignToParent(Alignment::BottomLeft, {Margin, -Margin});
        statusLabel = status.getWidget<widgets::LabelWidget>();

        update();
    }

    void InventoryPanel::growTurretColumns() {
        for (std::size_t turret = 0; turret < columnSlotCounts.size(); ++turret) {
            auto& count = columnSlotCounts[turret];
            const float x = Margin + static_cast<float>(turret) * TurretColumnPitch;
            for (; count < inventory.turretSpellSlotCount(turret); ++count) {
                const float y = SlotRowY + SlotSize + Gap + static_cast<float>(count) * (SlotSize + Gap);
                addSlot({SlotCollection::TurretSpell, count, turret}, {x, y});
            }
        }
    }

    void InventoryPanel::refreshItems() {
        growTurretColumns();
        for (const auto& [address, node, widget] : slots) {
            widget->visible = inventory.slotExists(address);
            widget->itemName = inventory.itemName(address).value_or("");
            if (const auto* icon = inventory.itemIcon(address)) widget->icon = *icon;
            else widget->icon.reset();
            widget->selected = inventory.selectedAddress() == address;
        }
        for (const auto& [turretIndex, node, widget] : modeToggles) {
            const auto* turret = inventory.turretAt(turretIndex);
            widget->text = !turret ? "-" : turret->getTargetMode() == inventory::TurretTargetMode::Automatic ? "A" : "M";
        }
    }

    void InventoryPanel::refreshGauges() {
        for (const auto& [turretIndex, widget] : statusBars) {
            const auto* turret = inventory.turretAt(turretIndex);
            widget->visible = turret != nullptr;
            if (!turret) continue;
            widget->mana = turret->getMana();
            widget->manaMax = turret->getStats().manaMax;
            widget->rechargeRemaining = turret->getRechargeRemaining();
            widget->rechargeTime = turret->getStats().rechargeTime;
        }
        for (const auto& [address, node, widget] : slots) {
            const auto uses = inventory.usesLeft(address);
            widget->usesLeft = uses ? std::max(0, *uses) : -1;
        }
    }

    void InventoryPanel::update() {
        if (!root) return;
        if (shownVersion != inventory.getVersion()) {
            shownVersion = inventory.getVersion();
            refreshItems();
        }
        refreshGauges();
    }

    bool InventoryPanel::capturesPointer(const sf::Vector2f position) const {
        if (blocker && blocker->contains(position)) return true;
        const auto over = [position](const UINode* node) { return node && node->contains(position); };
        return std::ranges::any_of(slots, [&](const SlotEntry& entry) { return entry.widget->visible && over(entry.node); }) ||
               std::ranges::any_of(modeToggles, [&](const ModeToggleEntry& entry) { return over(entry.node); });
    }

    bool InventoryPanel::consumeInteraction() {
        return std::exchange(interactionPending, false);
    }
}
