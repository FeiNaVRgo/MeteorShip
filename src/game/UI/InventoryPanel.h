#ifndef METEORSHIP_INVENTORYPANEL_H
#define METEORSHIP_INVENTORYPANEL_H

// Draws the inventory: turret mounts with their spell columns and mana bars in the
// top-left, spell slots in the top-right, and a status line. It does its own mouse
// handling, from the window events SceneMain hands it:
//   - hovering a slot shows the item's card (every stat, Noita style)
//   - dragging an item onto another slot moves it there (swapping with what is there);
//     a spell dropped on a turret goes into its first free spell slot
//   - dragging an item away from the inventory throws it out (the throw handler puts it
//     in space)
//   - clicking the A/M corner of a turret switches its aiming
// The widgets are refreshed when the inventory's version changes, and the bars every frame.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "game/Inventory/Inventory.h"
#include "engine/UI/PointerCapture.h"
#include "engine/nuklear_config.h"

namespace ms::engine::ui {
    class UINode;
    namespace widgets {
        struct ButtonWidget;
        struct InventorySlotWidget;
        struct LabelWidget;
        struct TurretStatusWidget;
    }
}

namespace ms::ui {
    class InventoryPanel final : public engine::ui::PointerCapture {
    public:
        // an item was dragged out of the inventory and let go at `releasedAt` (window pixels)
        using ThrowHandler = std::function<void(const inventory::SlotAddress& source, sf::Vector2f releasedAt)>;

    private:
        struct SlotEntry {
            inventory::SlotAddress address;
            engine::ui::UINode* node;
            engine::ui::widgets::InventorySlotWidget* widget;
        };
        struct ModeToggleEntry {
            std::size_t turretIndex;
            engine::ui::UINode* node;
            engine::ui::widgets::ButtonWidget* widget;
        };
        struct StatusEntry {
            std::size_t turretIndex;
            engine::ui::UINode* node;
            engine::ui::widgets::TurretStatusWidget* widget;
        };
        // the left button went down on an item; it is a drag once the mouse moves
        struct Drag {
            inventory::SlotAddress source;
            sf::Vector2f pressedAt;
            bool moving = false;
        };

        static constexpr float Margin = 12.f;
        static constexpr float HeaderHeight = 18.f;
        static constexpr float SlotSize = 34.f;
        static constexpr float Gap = 4.f;
        static constexpr float StatusWidth = 600.f;
        static constexpr float ModeButtonSize = 14.f;
        static constexpr float ManaBarGap = 2.f;
        static constexpr float ManaBarWidth = 8.f;
        static constexpr float TurretColumnPitch = SlotSize + ManaBarGap + ManaBarWidth + Gap;
        static constexpr float SlotRowY = Margin + HeaderHeight + Gap;
        // how far (px) the mouse moves with the button down before a press becomes a drag
        static constexpr float DragThreshold = 5.f;
        // letting go this close to a slot is a missed drop, not a throw
        static constexpr float DropMargin = 12.f;
        static constexpr const char* HelpText =
            "Drag items between slots. Drag one away from the inventory to throw it out.";

        inventory::Inventory& inventory;
        engine::ui::UINode* root = nullptr;
        engine::ui::widgets::LabelWidget* statusLabel = nullptr;
        std::vector<SlotEntry> slots;
        std::vector<ModeToggleEntry> modeToggles;
        std::vector<StatusEntry> statusBars;
        // per turret mount, how many spell slot widgets its column has
        std::vector<std::size_t> columnSlotCounts;
        std::optional<std::uint64_t> shownVersion;
        bool interactionPending = false;
        // a screen rect another panel covers (the shop), so clicks there don't fire the turrets
        std::optional<sf::FloatRect> blocker;
        bool enabled = true;
        // the mouse in window pixels; nullopt while it is outside the window
        std::optional<sf::Vector2f> pointer;
        std::optional<Drag> drag;
        ThrowHandler throwHandler;

        engine::ui::UINode& addLabel(std::string text, sf::Vector2f position, sf::Vector2f size);
        engine::ui::UINode& addSlot(const inventory::SlotAddress& address, sf::Vector2f position);
        void addTurretMount(std::size_t turretIndex, float x);
        // spell slot widgets for turrets that gained slots since the last refresh
        void growTurretColumns();
        // everything an edit can change
        void refreshItems();
        // what changes without an edit: mana, recharge, uses left
        void refreshGauges();
        // hover and drag outlines
        void refreshHighlights();

        // the slot at `point`; the A/M corner and the mana bars count as their turret's mount
        [[nodiscard]] std::optional<inventory::SlotAddress> slotAt(sf::Vector2f point) const;
        // the turret whose A/M corner is at `point`
        [[nodiscard]] std::optional<std::size_t> modeToggleAt(sf::Vector2f point) const;
        // on or close to any part of the inventory
        [[nodiscard]] bool nearPanel(sf::Vector2f point) const;
        // the slot the mouse is over when nothing is being dragged
        [[nodiscard]] std::optional<inventory::SlotAddress> hoveredSlot() const;
        [[nodiscard]] const engine::ui::UINode* nodeOf(const inventory::SlotAddress& address) const;
        [[nodiscard]] bool dragging() const { return drag && drag->moving; }

    public:
        explicit InventoryPanel(inventory::Inventory& inventory) : inventory(inventory) {}

        // makes the widgets under root (call once; root must outlive the panel's use)
        void build(engine::ui::UINode& root);
        // every frame, before the UI is drawn
        void update();
        // The item's card under the mouse, or the item being dragged, in front of every
        // other window. Call after the other panels are drawn.
        void drawOverlay(nk_context* ctx, sf::Vector2u window) const;

        // the mouse, in window pixels (SceneMain hands over the window's events)
        void pointerPressed(sf::Vector2f position);
        void pointerMoved(sf::Vector2f position);
        void pointerReleased(sf::Vector2f position);
        void pointerLeft();
        // the window lost focus: a drag in progress is put back
        void pointerCancelled();

        // off while the game is paused or over (or the console is open): no cards, and a
        // drag in progress is dropped back where it came from
        void setEnabled(bool on);
        void setThrowHandler(ThrowHandler handler) { throwHandler = std::move(handler); }
        // shown on the status line
        void showMessage(std::string message);

        void setBlocker(const std::optional<sf::FloatRect> rect) { blocker = rect; }

        [[nodiscard]] bool capturesPointer(sf::Vector2f position) const override;
        bool consumeInteraction() override;
    };
}

#endif //METEORSHIP_INVENTORYPANEL_H
