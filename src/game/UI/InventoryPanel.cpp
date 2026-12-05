#include "game/UI/InventoryPanel.h"

#include <algorithm>
#include <utility>

#include "game/Inventory/ItemInfo.h"
#include "game/UI/ItemCard.h"
#include "engine/UI/UINode.h"

namespace ms::ui {
    using inventory::SlotAddress;
    using inventory::SlotCollection;
    using Highlight = engine::ui::widgets::InventorySlotWidget::Highlight;

    namespace {
        sf::FloatRect rectOf(const engine::ui::UINode& node) { return {node.absPos, node.absSize}; }

        // the rect grown by `by` on every side
        bool nearRect(const sf::FloatRect rect, const sf::Vector2f point, const float by) {
            return point.x >= rect.position.x - by && point.y >= rect.position.y - by &&
                   point.x < rect.position.x + rect.size.x + by && point.y < rect.position.y + rect.size.y + by;
        }
    }

    engine::ui::UINode& InventoryPanel::addLabel(std::string text, const sf::Vector2f position, const sf::Vector2f size) {
        auto& node = root->add(engine::ui::widgets::LabelWidget{.text = std::move(text)}, size);
        node.alignToParent(engine::ui::Alignment::TopLeft, position);
        return node;
    }

    engine::ui::UINode& InventoryPanel::addSlot(const SlotAddress& address, const sf::Vector2f position) {
        auto& node = root->add(engine::ui::widgets::InventorySlotWidget{}, {SlotSize, SlotSize});
        node.alignToParent(engine::ui::Alignment::TopLeft, position);
        slots.push_back({address, &node, node.getWidget<engine::ui::widgets::InventorySlotWidget>()});
        return node;
    }

    void InventoryPanel::addTurretMount(const std::size_t turretIndex, const float x) {
        addSlot({SlotCollection::TurretMount, turretIndex}, {x, SlotRowY});

        // the A/M target mode toggle in the slot's bottom-right corner; the panel takes
        // its clicks (pointerPressed), the button only shows the mode
        auto& toggle = root->add(engine::ui::widgets::ButtonWidget{.text = "A"}, {ModeButtonSize, ModeButtonSize});
        toggle.alignToParent(engine::ui::Alignment::TopLeft,
                             {x + SlotSize - ModeButtonSize, SlotRowY + SlotSize - ModeButtonSize});
        modeToggles.push_back({turretIndex, &toggle, toggle.getWidget<engine::ui::widgets::ButtonWidget>()});

        // mana and recharge bars to the right of the slot
        auto& bars = root->add(engine::ui::widgets::TurretStatusWidget{}, {ManaBarWidth, SlotSize});
        bars.alignToParent(engine::ui::Alignment::TopLeft, {x + SlotSize + ManaBarGap, SlotRowY});
        statusBars.push_back({turretIndex, &bars, bars.getWidget<engine::ui::widgets::TurretStatusWidget>()});
    }

    void InventoryPanel::build(engine::ui::UINode& node) {
        root = &node;
        slots.clear();
        modeToggles.clear();
        statusBars.clear();
        shownVersion.reset();
        drag.reset();

        const auto turretCount = inventory.turretMountCount();
        const auto spellCount = inventory.spellSlotCount();
        const auto rowWidth = [](const std::size_t count, const float pitch) {
            return count == 0 ? 0.f : static_cast<float>(count) * pitch - Gap;
        };

        addLabel("TURRETS", {Margin, Margin}, {rowWidth(turretCount, TurretColumnPitch), HeaderHeight});
        addLabel("SPELLS", {0.f, Margin}, {rowWidth(spellCount, SlotSize + Gap), HeaderHeight})
            .alignToParent(engine::ui::Alignment::TopRight, {-Margin, Margin});

        for (std::size_t i = 0; i < turretCount; ++i) {
            addTurretMount(i, Margin + static_cast<float>(i) * TurretColumnPitch);
        }
        for (std::size_t i = 0; i < spellCount; ++i) {
            addSlot({SlotCollection::SpellInventory, i}, {0.f, SlotRowY})
                .alignToParent(engine::ui::Alignment::TopRight,
                               {-Margin - static_cast<float>(spellCount - i - 1) * (SlotSize + Gap), SlotRowY});
        }
        columnSlotCounts.assign(turretCount, 0);

        auto& status = addLabel(HelpText, {Margin, 0.f}, {StatusWidth, HeaderHeight});
        status.alignToParent(engine::ui::Alignment::BottomLeft, {Margin, -Margin});
        statusLabel = status.getWidget<engine::ui::widgets::LabelWidget>();

        update();
    }

    void InventoryPanel::growTurretColumns() {
        for (std::size_t turret = 0; turret < columnSlotCounts.size(); ++turret) {
            auto& count = columnSlotCounts[turret];
            const float x = Margin + static_cast<float>(turret) * TurretColumnPitch;
            for (; count < inventory.turretCapacity(turret); ++count) {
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
        }
        for (const auto& [turretIndex, node, widget] : modeToggles) {
            const auto* turret = inventory.turretAt(turretIndex);
            widget->text = !turret ? "-" : turret->getTargetMode() == inventory::TurretTargetMode::Automatic ? "A" : "M";
        }
        // the dragged item may be gone (used up, or moved by a script)
        if (drag && !inventory.hasItem(drag->source)) drag.reset();
    }

    void InventoryPanel::refreshGauges() {
        for (const auto& [turretIndex, node, widget] : statusBars) {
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

    void InventoryPanel::refreshHighlights() {
        const auto hovered = hoveredSlot();
        const auto target = dragging() && pointer ? slotAt(*pointer) : std::nullopt;
        // a spell dropped on a turret goes into the turret: its mount lights up
        for (const auto& [address, node, widget] : slots) {
            auto highlight = Highlight::None;
            if (dragging()) {
                if (address == drag->source) highlight = Highlight::Dragged;
                else if (address == target) {
                    highlight = inventory.canMove(drag->source, address) ? Highlight::DropAllowed : Highlight::DropRefused;
                }
            } else if (address == hovered && inventory.hasItem(address)) {
                highlight = Highlight::Hovered;
            }
            widget->highlight = highlight;
        }
    }

    void InventoryPanel::update() {
        if (!root) return;
        if (shownVersion != inventory.getVersion()) {
            shownVersion = inventory.getVersion();
            refreshItems();
        }
        refreshGauges();
        refreshHighlights();
    }

    const engine::ui::UINode* InventoryPanel::nodeOf(const SlotAddress& address) const {
        const auto entry = std::ranges::find(slots, address, &SlotEntry::address);
        return entry != slots.end() ? entry->node : nullptr;
    }

    std::optional<SlotAddress> InventoryPanel::slotAt(const sf::Vector2f point) const {
        if (blocker && blocker->contains(point)) return std::nullopt;
        if (const auto turret = modeToggleAt(point)) return SlotAddress{SlotCollection::TurretMount, *turret};
        for (const auto& [address, node, widget] : slots) {
            if (widget->visible && node->contains(point)) return address;
        }
        for (const auto& [turretIndex, node, widget] : statusBars) {
            if (widget->visible && node->contains(point)) return SlotAddress{SlotCollection::TurretMount, turretIndex};
        }
        return std::nullopt;
    }

    std::optional<std::size_t> InventoryPanel::modeToggleAt(const sf::Vector2f point) const {
        for (const auto& [turretIndex, node, widget] : modeToggles) {
            if (inventory.turretAt(turretIndex) && node->contains(point)) return turretIndex;
        }
        return std::nullopt;
    }

    bool InventoryPanel::nearPanel(const sf::Vector2f point) const {
        return std::ranges::any_of(slots, [&](const SlotEntry& entry) {
            return entry.widget->visible && nearRect(rectOf(*entry.node), point, DropMargin);
        });
    }

    std::optional<SlotAddress> InventoryPanel::hoveredSlot() const {
        if (!enabled || dragging() || !pointer) return std::nullopt;
        return slotAt(*pointer);
    }

    void InventoryPanel::pointerPressed(const sf::Vector2f position) {
        pointer = position;
        drag.reset(); // one whose let-go never arrived
        if (!enabled || (blocker && blocker->contains(position))) return;
        if (const auto turret = modeToggleAt(position)) {
            interactionPending = true;
            inventory.toggleTurretTargetMode(*turret);
            return;
        }
        const auto address = slotAt(position);
        if (!address) return;
        interactionPending = true;
        if (inventory.hasItem(*address)) drag = Drag{.source = *address, .pressedAt = position};
    }

    void InventoryPanel::pointerMoved(const sf::Vector2f position) {
        pointer = position;
        if (drag && !drag->moving && (position - drag->pressedAt).length() >= DragThreshold) drag->moving = true;
    }

    void InventoryPanel::pointerReleased(const sf::Vector2f position) {
        pointer = position;
        if (!drag) return;
        const auto finished = *std::exchange(drag, std::nullopt);
        // a click without a drag does nothing; hovering already shows the card
        if (!finished.moving || !enabled || !inventory.hasItem(finished.source)) return;
        interactionPending = true;

        if (const auto target = slotAt(position)) {
            if (*target == finished.source) return; // put back where it was
            showMessage(inventory.moveItem(finished.source, *target).message);
            return;
        }
        // let go next to a slot, or over the shop: probably a missed drop, so it stays
        if (nearPanel(position) || (blocker && blocker->contains(position))) {
            showMessage("Drop it on a slot, or further away to throw it out.");
            return;
        }
        if (throwHandler) throwHandler(finished.source, position);
    }

    void InventoryPanel::pointerLeft() {
        pointer.reset();
    }

    void InventoryPanel::pointerCancelled() {
        pointer.reset();
        drag.reset();
    }

    void InventoryPanel::setEnabled(const bool on) {
        if (on == enabled) return;
        enabled = on;
        if (!on) drag.reset();
    }

    void InventoryPanel::showMessage(std::string message) {
        if (statusLabel) statusLabel->text = std::move(message);
    }

    void InventoryPanel::drawOverlay(nk_context* ctx, const sf::Vector2u window) const {
        if (!enabled || !root) return;

        if (dragging()) {
            if (!pointer) return;
            const auto& source = drag->source;
            drawDraggedIcon(ctx, "InventoryDrag", *pointer, SlotSize, inventory.itemIcon(source),
                            inventory.itemName(source).value_or(""));
            return;
        }

        const auto hovered = hoveredSlot();
        if (!hovered) return;
        const auto* node = nodeOf(*hovered);
        if (!node) return;
        const ItemCardOptions options{.windowName = "InventoryCard", .inFront = true};
        if (hovered->holdsSpell()) {
            const auto* spell = inventory.spellAt(*hovered);
            if (!spell) return;
            drawItemCard(ctx, window, rectOf(*node), {.info = inventory::describe(*spell), .icon = spell->getIcon()},
                         options);
        } else if (const auto* turret = inventory.turretAt(hovered->index)) {
            drawItemCard(ctx, window, rectOf(*node),
                         {.info = inventory::describe(*turret), .icon = turret->getIcon(), .turret = turret}, options);
        }
    }

    bool InventoryPanel::capturesPointer(const sf::Vector2f position) const {
        if (drag) return true;
        if (blocker && blocker->contains(position)) return true;
        return slotAt(position).has_value();
    }

    bool InventoryPanel::consumeInteraction() {
        return std::exchange(interactionPending, false);
    }
}
