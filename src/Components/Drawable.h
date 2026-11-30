//
// Created by iformat on 6/19/26.
//

#ifndef METEORSHIP_DRAWABLE_H
#define METEORSHIP_DRAWABLE_H

#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "Graphics/AnimatedSprite.h"

namespace ms::components {
    struct Drawable {
        std::optional<sf::VertexArray> vertices;
        std::optional<sf::Texture> texture;
        std::optional<graphics::AnimatedSprite> sprite;
        // while above 0 the sprite is drawn with a red tint (seconds; set on hits)
        float flashFor = 0.f;
        // 0: drawn normally. Above 0: also drawn into the glow (emissive) buffer at this
        // brightness, so it blooms. 1 is the sprite's own brightness; up to 4 makes
        // small things (bullets) glow harder. Bullets, effects and pickups glow.
        float glow = 0.f;
        //think we should make a field with based on what we are drawing so we know what views to use
        //now we can make static functions for initialization of vertices
    };
}

#endif //METEORSHIP_DRAWABLE_H
