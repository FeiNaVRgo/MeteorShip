#ifndef METEORSHIP_POINTERCAPTURE_H
#define METEORSHIP_POINTERCAPTURE_H

#include <SFML/System/Vector2.hpp>

namespace ms::engine::ui {
    // Something on screen that takes mouse clicks, so the game knows not to fire the
    // turrets through it.
    class PointerCapture {
    public:
        virtual ~PointerCapture() = default;
        // the mouse (window pixels) is over a part that takes clicks
        [[nodiscard]] virtual bool capturesPointer(sf::Vector2f position) const = 0;
        // true once after a click landed on it
        virtual bool consumeInteraction() = 0;
    };
}

#endif //METEORSHIP_POINTERCAPTURE_H
