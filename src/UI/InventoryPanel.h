#ifndef METEORSHIP_INVENTORYPANEL_H
#define METEORSHIP_INVENTORYPANEL_H

// Draws the inventory: turret mounts with their spell columns and mana bars in the
// top-left, spell slots in the top-right, and a status line. Clicks become
// Inventory::clickSlot calls. The widgets are refreshed when the inventory's version
// changes, and the bars every frame.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "Inventory/Inventory.h"
#include "UI/PointerCapture.h"

namespace ms::ui {
    class UINode;
    namespace widgets {
        struct ButtonWidget;
        struct InventorySlotWidget;
        struct LabelWidget;
        struct TurretStatusWidget;
    }

    class InventoryPanel final : public PointerCapture {
        struct SlotEntry {
            inventory::SlotAddress address;
            UINode* node;
            widgets::InventorySlotWidget* widget;
        };
        struct ModeToggleEntry {
            std::size_t turretIndex;
            UINode* node;
            widgets::ButtonWidget* widget;
        };
        struct StatusEntry {
            std::size_t turretIndex;
            widgets::TurretStatusWidget* widget;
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

        inventory::Inventory& inventory;
        UINode* root = nullptr;
        widgets::LabelWidget* statusLabel = nullptr;
        std::vector<SlotEntry> slots;
        std::vector<ModeToggleEntry> modeToggles;
        std::vector<StatusEntry> statusBars;
        // per turret mount, how many spell slot widgets its column has
        std::vector<std::size_t> columnSlotCounts;
        std::optional<std::uint64_t> shownVersion;
        bool interactionPending = false;
        // a screen rect another panel covers (the shop), so clicks there don't fire the turrets
        std::optional<sf::FloatRect> blocker;

        UINode& addLabel(std::string text, sf::Vector2f position, sf::Vector2f size);
        UINode& addSlot(const inventory::SlotAddress& address, sf::Vector2f position);
        void addTurretMount(std::size_t turretIndex, float x);
        // spell slot widgets for turrets that gained slots since the last refresh
        void growTurretColumns();
        // everything an edit can change
        void refreshItems();
        // what changes without an edit: mana, recharge, uses left
        void refreshGauges();

    public:
        explicit InventoryPanel(inventory::Inventory& inventory) : inventory(inventory) {}

        // makes the widgets under root (call once; root must outlive the panel's use)
        void build(UINode& root);
        // every frame, before the UI is drawn
        void update();

        void setBlocker(const std::optional<sf::FloatRect> rect) { blocker = rect; }

        [[nodiscard]] bool capturesPointer(sf::Vector2f position) const override;
        bool consumeInteraction() override;
    };
}

#endif //METEORSHIP_INVENTORYPANEL_H
