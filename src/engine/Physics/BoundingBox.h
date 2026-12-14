#ifndef METEORSHIP_BOUNDINGBOX_H
#define METEORSHIP_BOUNDINGBOX_H

#include <SFML/Graphics/Rect.hpp>
#include "engine/ECS/ComponentMark.h"

namespace ms::engine::physics {
    struct MS_COMPONENT BoundingBox {
        sf::FloatRect bounds;
    };
}

#endif //METEORSHIP_BOUNDINGBOX_H
