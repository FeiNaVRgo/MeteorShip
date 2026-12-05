#ifndef METEORSHIP_ITEMCARD_H
#define METEORSHIP_ITEMCARD_H

// Noita-style item cards: a spell's or turret's name and icon, its kind, a line about
// it, every stat it sets, and for a turret the spells it holds. Also the little
// "Press E to pick up ..." prompt. Each is its own see-through Nuklear window that
// takes no input; overlays the mouse is working with (the hover card, the dragged
// item) are brought in front of the other panels.

#include <string>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

#include "game/Inventory/ItemInfo.h"
#include "engine/nuklear_config.h"

namespace ms::inventory {
    class Turret;
}

namespace ms::components {
    struct Pickup;
}

namespace ms::ui {
    struct ItemCardContent {
        const inventory::ItemInfo& info;
        const sf::Sprite* icon = nullptr;
        const inventory::Turret* turret = nullptr; // its spells are shown as a row of icons
    };

    struct ItemCardOptions {
        const char* windowName = "ItemCard"; // one card per name per frame
        bool inFront = false;                // pulled in front of every other window
    };

    inline constexpr float ItemCardWidth = 260.f;

    // The card next to `anchor` (window pixels): to its right, or to its left when it
    // doesn't fit there, and always inside the window.
    void drawItemCard(nk_context* ctx, sf::Vector2u window, sf::FloatRect anchor, const ItemCardContent& content,
                      const ItemCardOptions& options = {});

    // one line of text in a small window centred above `point` (window pixels)
    void drawPrompt(nk_context* ctx, const char* windowName, sf::Vector2u window, sf::Vector2f point,
                    const std::string& text, nk_color color);

    // "Press E to pick up ..." above an item lying in space at `center` (window pixels),
    // or in red that there's no room for it, and the item's card beside it
    void drawPickupPrompt(nk_context* ctx, sf::Vector2u window, sf::Vector2f center, const components::Pickup& pickup,
                          bool room);

    // the icon in a slot-sized window at `center`, in front of everything: the item being dragged
    void drawDraggedIcon(nk_context* ctx, const char* windowName, sf::Vector2f center, float size,
                         const sf::Sprite* icon, const std::string& fallbackText);
}

#endif //METEORSHIP_ITEMCARD_H
