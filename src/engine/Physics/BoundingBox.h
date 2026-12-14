#ifndef METEORSHIP_BOUNDINGBOX_H
#define METEORSHIP_BOUNDINGBOX_H

#include <SFML/Graphics/Rect.hpp>

namespace ms::engine::physics {
    struct BoundingBox {
        sf::FloatRect bounds;
    };
}

#endif //METEORSHIP_BOUNDINGBOX_H
