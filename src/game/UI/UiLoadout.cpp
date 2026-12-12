#include "game/UI/Ui.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"

// The TAB loadout: every turret with its spell slots (wrapping every 13, so a turret of 26
// slots is two short lines), the backpack, and the card of what the mouse is over or
// dragging. The game keeps running behind it. Its mouse handling is Ui::handle's: drag an
// item onto a slot to move it (swapping), onto a turret to put it in its first free slot,
// out of the panel to throw it away; click a turret's A/M tag to switch its aim.

namespace ms::ui {
    using namespace draw;
    using inventory::SlotAddress;
    using inventory::SlotCollection;

    namespace {
        constexpr float Margin = 16.f;
        constexpr float Padding = 16.f;
        constexpr float MountSize = 48.f;
        constexpr float SlotSize = 36.f;
        constexpr float SlotPitch = 40.f;
        constexpr std::size_t SlotsPerLine = 13;
        constexpr std::size_t BackpackPerLine = 12;
        constexpr float BlockGap = 14.f;
        constexpr float DragThreshold = 5.f;
        constexpr float MessageSeconds = 6.f;
        constexpr const char* Help = "Drag to move. Drag out of the panel to throw away. Click A/M to switch aim.";

        float lineWidth(const std::size_t slots, const std::size_t perLine) {
            const auto columns = std::min(slots, perLine);
            return columns == 0 ? 0.f : static_cast<float>(columns) * SlotPitch - (SlotPitch - SlotSize);
        }

        std::size_t linesOf(const std::size_t slots, const std::size_t perLine) {
            return slots == 0 ? 1 : (slots + perLine - 1) / perLine;
        }

        bool inside(const sf::FloatRect rect, const sf::Vector2f point, const float grow = 0.f) {
            return point.x >= rect.position.x - grow && point.y >= rect.position.y - grow &&
                   point.x < rect.position.x + rect.size.x + grow && point.y < rect.position.y + rect.size.y + grow;
        }

        sf::FloatRect floatRect(const struct nk_rect rect) { return {{rect.x, rect.y}, {rect.w, rect.h}}; }

        // the kinds' colours, in words
        constexpr std::pair<Kind, const char*> Legend[] = {{Kind::Projectile, "Projectile"},
                                                           {Kind::Modifier, "Modifier"},
                                                           {Kind::Multicast, "Multicast"},
                                                           {Kind::Trigger, "Trigger"},
                                                           {Kind::Utility, "Utility"}};
    }

    std::vector<ThrowRequest> Ui::loadout(const LoadoutView& view) {
        auto& state = loadoutState;
        auto& inventory = view.inventory;
        state.inventory = &inventory;
        state.enabled = view.enabled;
        state.blocker = view.blocker;
        if (inventory.getVersion() != state.kindsVersion) {
            state.kindsVersion = inventory.getVersion();
            state.kinds.clear();
        }
        // the dragged item may be gone (used up, or moved by a script)
        if (state.drag && !inventory.hasItem(state.drag->source)) state.drag.reset();
        if (!view.enabled) state.drag.reset();

        state.shown = view.open;
        // what the mouse is over, by where the slots were drawn last frame
        const bool live = view.enabled;
        const auto hovered = view.open && live && !dragging() && state.pointer ? slotAt(*state.pointer) : std::nullopt;
        const auto target = view.open && live && dragging() && state.pointer ? slotAt(*state.pointer) : std::nullopt;
        state.slots.clear();
        state.aims.clear();
        if (!view.open) {
            state.drag.reset();
            state.panel = {};
            return std::exchange(state.throws, {});
        }

        // ---- size: as wide as the longest line of slots, the backpack or the legend ----
        const auto mounts = inventory.turretMountCount();
        std::size_t widest = 1;
        for (std::size_t i = 0; i < mounts; ++i) widest = std::max(widest, inventory.turretCapacity(i));
        float legendWidth = 0.f;
        for (const auto& [kind, name] : Legend) legendWidth += 16.f + fonts.small.width(name) + 14.f;
        const float slotsLeft = MountSize + 12.f;
        const float content = std::max({slotsLeft + std::max(lineWidth(widest, SlotsPerLine), 220.f),
                                        lineWidth(inventory.spellSlotCount(), BackpackPerLine), legendWidth,
                                        fonts.small.width(Help)});
        float height = Padding + 26.f + BlockGap;
        for (std::size_t i = 0; i < mounts; ++i) {
            const auto capacity = inventory.turretAt(i) ? inventory.turretCapacity(i) : 0;
            const float slots = static_cast<float>(linesOf(capacity, SlotsPerLine)) * SlotPitch - (SlotPitch - SlotSize);
            height += (inventory.turretAt(i) ? std::max(MountSize, 20.f + 6.f + slots + 6.f + 4.f + 5.f) : MountSize) + BlockGap;
        }
        const auto backpackLines = linesOf(inventory.spellSlotCount(), BackpackPerLine);
        height += 2.f + 12.f + 14.f + 8.f + static_cast<float>(backpackLines) * SlotPitch - (SlotPitch - SlotSize) + 14.f;
        height += 14.f + 12.f + 18.f + Padding;
        const auto panel = nk_rect(Margin, Margin, std::round(content + 2.f * Padding), std::round(height));
        state.panel = floatRect(panel);

        if (beginLayer("Loadout", true)) {
            auto* paint = canvas();
            const auto glass = dither();
            frame(paint, panel, PanelBorder, PanelFill, 4.f, 2.f, &glass);
            const float x = panel.x + Padding;
            float y = panel.y + Padding;

            // ---- header ----
            haloText(paint, fonts.numberLarge, x, y + 22.f, "LOADOUT", Cyan);
            const float closeWidth = fonts.label.width("CLOSE");
            text(paint, fonts.label, panel.x + panel.w - Padding - closeWidth, y + 18.f, "CLOSE", Label);
            const float keyWidth = fonts.labelBold.width("TAB") + 10.f;
            keycap(paint, fonts.labelBold, panel.x + panel.w - Padding - closeWidth - 8.f - keyWidth, y + 13.f, "TAB", PanelBorder, Text);
            y += 26.f + BlockGap;

            // ---- each mount: its turret, its slots in firing order, its mana ----
            for (std::size_t i = 0; i < mounts; ++i) {
                const SlotAddress mountAddress{SlotCollection::TurretMount, i};
                const auto mount = nk_rect(x, y, MountSize, MountSize);
                state.slots.push_back({mountAddress, floatRect(mount)});
                const auto* turret = inventory.turretAt(i);
                if (!turret) {
                    const bool targeted = target == mountAddress;
                    const bool allowed = targeted && state.drag && inventory.canMove(state.drag->source, mountAddress);
                    if (targeted) frame(paint, mount, allowed ? Cyan : Worse, allowed ? CyanDeep : nk_color{48, 12, 22, 255}, 2.f);
                    else dashed(paint, mount, SlotEmpty);
                    textIn(paint, fonts.label, nk_rect(x + slotsLeft, y, content - slotsLeft, MountSize), "EMPTY MOUNT", Label);
                    y += MountSize + BlockGap;
                    continue;
                }

                drawSlot(paint, mount, mountAddress, inventory, hovered, target);
                const bool manual = turret->getTargetMode() == inventory::TurretTargetMode::Manual;
                const auto tag = nk_rect(mount.x + mount.w - 14.f, mount.y, 14.f, 14.f);
                rect(paint, tag, manual ? Cyan : Background);
                textIn(paint, fonts.labelBold, tag, manual ? "M" : "A", manual ? Ink : Label, Align::Center);
                state.aims.emplace_back(i, floatRect(tag));

                const auto capacity = inventory.turretCapacity(i);
                const float left = x + slotsLeft;
                const float width = std::max(lineWidth(capacity, SlotsPerLine), 220.f);
                std::size_t filled = 0;
                for (std::size_t s = 0; s < capacity; ++s) {
                    if (inventory.hasItem({SlotCollection::TurretSpell, s, i})) ++filled;
                }
                const auto& stats = turret->getStats();
                const auto header = nk_rect(left, y, width, 20.f);
                text(paint, fonts.number, left, baselineIn(fonts.number, header), turret->getName(), Text);
                const auto count = std::format("{}/{}", filled, capacity);
                text(paint, fonts.label, left + fonts.number.width(turret->getName()) + 10.f, baselineIn(fonts.label, header), count,
                     Label);
                const auto mana = std::format("{:.0f}/{:.0f}", std::floor(turret->getMana()), stats.manaMax);
                textIn(paint, fonts.number, header, mana, Cyan, Align::Right);

                const float top = y + 26.f;
                for (std::size_t s = 0; s < capacity; ++s) {
                    const SlotAddress address{SlotCollection::TurretSpell, s, i};
                    const auto box = nk_rect(left + static_cast<float>(s % SlotsPerLine) * SlotPitch,
                                             top + static_cast<float>(s / SlotsPerLine) * SlotPitch, SlotSize, SlotSize);
                    state.slots.push_back({address, floatRect(box)});
                    drawSlot(paint, box, address, inventory, hovered, target);
                }
                const float slotsBottom = top + static_cast<float>(linesOf(capacity, SlotsPerLine)) * SlotPitch - (SlotPitch - SlotSize);
                const float manaFraction = stats.manaMax > 0.f ? turret->getMana() / stats.manaMax : 0.f;
                ticks(paint, nk_rect(left, slotsBottom + 6.f, width, 4.f), manaFraction, Cyan, BarOff);
                if (turret->getRechargeRemaining() > 0.f && stats.rechargeTime > 0.f) {
                    const float remaining = std::clamp(turret->getRechargeRemaining() / stats.rechargeTime, 0.f, 1.f);
                    rect(paint, nk_rect(left, slotsBottom + 13.f, std::round(width * remaining), 2.f), Text);
                }
                y = std::max(y + MountSize, slotsBottom + 6.f + 4.f + 5.f) + BlockGap;
            }

            // ---- the backpack ----
            rect(paint, nk_rect(x, y, content, 2.f), Rule);
            y += 2.f + 12.f;
            int carried = 0;
            for (std::size_t s = 0; s < inventory.spellSlotCount(); ++s) {
                if (inventory.hasItem({SlotCollection::SpellInventory, s})) ++carried;
            }
            text(paint, fonts.label, x, y + 11.f, "BACKPACK", Label);
            const auto packCount = std::format("{}/{}", carried, inventory.spellSlotCount());
            text(paint, fonts.number, x + content - fonts.number.width(packCount), y + 11.f, packCount, Text);
            y += 14.f + 8.f;
            for (std::size_t s = 0; s < inventory.spellSlotCount(); ++s) {
                const SlotAddress address{SlotCollection::SpellInventory, s};
                const auto box = nk_rect(x + static_cast<float>(s % BackpackPerLine) * SlotPitch,
                                         y + static_cast<float>(s / BackpackPerLine) * SlotPitch, SlotSize, SlotSize);
                state.slots.push_back({address, floatRect(box)});
                drawSlot(paint, box, address, inventory, hovered, target);
            }
            y += static_cast<float>(backpackLines) * SlotPitch - (SlotPitch - SlotSize) + 14.f;

            // ---- what the colours mean, and what to do ----
            float lx = x;
            for (const auto& [kind, name] : Legend) {
                rect(paint, nk_rect(lx, y + 2.f, 10.f, 10.f), colorsOf(kind).line);
                lx += 16.f;
                text(paint, fonts.small, lx, y + 11.f, name, Label);
                lx += fonts.small.width(name) + 14.f;
            }
            y += 14.f + 12.f;
            const bool recent = !message.empty() && messageAge < MessageSeconds;
            text(paint, fonts.small, x, y + 12.f, recent ? message : Help, recent ? TextDim : Label);
        }
        nk_end(ctx);

        // ---- the card of what is dragged, else of what the mouse is over, beside the panel ----
        const sf::Vector2f cardAt{panel.x + panel.w + 12.f, panel.y};
        const auto showCard = [&](const SlotAddress& address) {
            if (address.holdsSpell()) {
                if (const auto* spell = inventory.spellAt(address)) {
                    itemCard("LoadoutCard", cardAt, inventory::describe(*spell), spell->getIcon(), nullptr);
                }
            } else if (const auto* turret = inventory.turretAt(address.index)) {
                itemCard("LoadoutCard", cardAt, inventory::describe(*turret), turret->getIcon(), turret);
            }
        };
        if (live && dragging()) {
            showCard(state.drag->source);
            // the item under the mouse, in front of everything
            if (state.pointer) {
                const auto* spell = state.drag->source.holdsSpell() ? inventory.spellAt(state.drag->source) : nullptr;
                const auto* turret = state.drag->source.holdsSpell() ? nullptr : inventory.turretAt(state.drag->source.index);
                const auto* icon = spell ? spell->getIcon() : turret ? turret->getIcon() : nullptr;
                const auto colors = spell ? colorsOf(kindOf(*spell)) : colorsOf(Kind::Turret);
                const auto ghost = nk_rect(std::round(state.pointer->x - SlotSize / 2.f), std::round(state.pointer->y - SlotSize / 2.f),
                                           SlotSize, SlotSize);
                nk_window_set_bounds(ctx, "LoadoutDrag", ghost);
                if (nk_begin(ctx, "LoadoutDrag", ghost, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
                    nk_push_scissor(canvas(), ghost);
                    frame(canvas(), ghost, Cyan, colors.fill, 2.f);
                    if (icon) sprite(canvas(), inset(ghost, 4.f), *icon);
                }
                nk_end(ctx);
                nk_window_set_focus(ctx, "LoadoutDrag");
            }
        } else if (hovered && inventory.hasItem(*hovered)) {
            showCard(*hovered);
        }
        return std::exchange(state.throws, {});
    }

    void Ui::drawSlot(nk_command_buffer* paint, const struct nk_rect box, const SlotAddress& address,
                      const inventory::Inventory& inventory, const std::optional<SlotAddress> hovered,
                      const std::optional<SlotAddress> target) {
        const auto& state = loadoutState;
        const auto* spell = address.holdsSpell() ? inventory.spellAt(address) : nullptr;
        const auto* turret = address.holdsSpell() ? nullptr : inventory.turretAt(address.index);
        const auto* icon = spell ? spell->getIcon() : turret ? turret->getIcon() : nullptr;
        const bool full = spell || turret;
        const bool source = dragging() && state.drag->source == address;
        const bool targeted = dragging() && target == address && !source;

        KindColors colors{SlotEmpty, Clear};
        if (spell) colors = colorsOf(kindOf(*spell));
        else if (turret) colors = {CyanMid, SlotFill};

        if (targeted) {
            const bool allowed = inventory.canMove(state.drag->source, address);
            frame(paint, box, allowed ? Cyan : Worse, allowed ? CyanDeep : nk_color{48, 12, 22, 255}, 2.f);
            if (icon) sprite(paint, inset(box, 4.f), *icon, {255, 255, 255, 90});
        } else if (source) {
            dashed(paint, box, Rule);
            if (icon) sprite(paint, inset(box, 4.f), *icon, {255, 255, 255, 60});
            return;
        } else if (!full) {
            dashed(paint, box, SlotEmpty);
            return;
        } else {
            const bool lit = hovered == address;
            frame(paint, box, lit ? Cyan : colors.line, lit ? CyanDeep : colors.fill, 2.f);
            if (icon) sprite(paint, inset(box, 4.f), *icon);
        }

        // uses left, in the corner; red once used up
        if (const auto uses = inventory.usesLeft(address)) {
            const auto count = std::to_string(std::max(0, *uses));
            const float width = fonts.number.width(count) + 4.f;
            const auto badge = nk_rect(box.x + box.w - width - 1.f, box.y + box.h - 13.f, width, 12.f);
            rect(paint, badge, Background);
            textIn(paint, fonts.number, badge, count, *uses <= 0 ? Worse : Text, Align::Center);
        }
    }

    // ---- the mouse ----

    std::optional<SlotAddress> Ui::slotAt(const sf::Vector2f point) const {
        const auto& state = loadoutState;
        if (!state.shown || (state.blocker && inside(*state.blocker, point))) return std::nullopt;
        if (const auto turret = aimTagAt(point)) return SlotAddress{SlotCollection::TurretMount, *turret};
        for (const auto& [address, rect] : state.slots) {
            if (inside(rect, point)) return address;
        }
        return std::nullopt;
    }

    std::optional<std::size_t> Ui::aimTagAt(const sf::Vector2f point) const {
        for (const auto& [turret, rect] : loadoutState.aims) {
            if (inside(rect, point)) return turret;
        }
        return std::nullopt;
    }

    void Ui::pointerPressed(const sf::Vector2f position) {
        auto& state = loadoutState;
        state.pointer = position;
        state.drag.reset(); // one whose let-go never arrived
        if (!state.shown || !state.enabled || !state.inventory || (state.blocker && inside(*state.blocker, position))) return;
        if (const auto turret = aimTagAt(position)) {
            state.interactionPending = true;
            state.inventory->toggleTurretTargetMode(*turret);
            return;
        }
        const auto address = slotAt(position);
        if (!address) {
            // a click on the panel itself is the panel's, not the guns'
            if (inside(state.panel, position)) state.interactionPending = true;
            return;
        }
        state.interactionPending = true;
        if (state.inventory->hasItem(*address)) state.drag = Drag{.source = *address, .pressedAt = position};
    }

    void Ui::pointerMoved(const sf::Vector2f position) {
        auto& state = loadoutState;
        state.pointer = position;
        if (state.drag && !state.drag->moving && (position - state.drag->pressedAt).length() >= DragThreshold) {
            state.drag->moving = true;
        }
    }

    void Ui::pointerReleased(const sf::Vector2f position) {
        auto& state = loadoutState;
        state.pointer = position;
        if (!state.drag) return;
        const auto finished = *std::exchange(state.drag, std::nullopt);
        // a click without a drag does nothing; hovering already shows the card
        if (!finished.moving || !state.enabled || !state.shown || !state.inventory || !state.inventory->hasItem(finished.source)) {
            return;
        }
        state.interactionPending = true;
        if (const auto target = slotAt(position)) {
            if (*target == finished.source) return; // put back where it was
            showMessage(state.inventory->moveItem(finished.source, *target).message);
            return;
        }
        // let go on the panel, or over the shop: probably a missed drop, so it stays
        if (inside(state.panel, position, 12.f) || (state.blocker && inside(*state.blocker, position))) {
            showMessage("Drop it on a slot, or out of the panel to throw it away.");
            return;
        }
        state.throws.push_back({finished.source, position});
    }

    bool Ui::capturesPointer(const sf::Vector2f position) const {
        const auto& state = loadoutState;
        if (state.drag) return true;
        if (stage->captures(position)) return true;
        if (state.blocker && inside(*state.blocker, position)) return true;
        return state.shown && state.enabled && inside(state.panel, position);
    }

    bool Ui::consumeInteraction() {
        const bool views = stage->consumeInteraction();
        return std::exchange(loadoutState.interactionPending, false) || views;
    }
}
