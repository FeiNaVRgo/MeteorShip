
#ifndef METEORSHIP_ANIMATEDSPRITE_H
#define METEORSHIP_ANIMATEDSPRITE_H

#include <SFML/Graphics/Texture.hpp>
#include <optional>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Time.hpp>

namespace ms::engine::graphics {
    struct AnimatedSprite {
        sf::Sprite sprite;
        sf::IntRect rect;
        int number_of_sprites;
        std::optional<std::vector<int>> order_of_sprites;
        int i = 0;
        // seconds each frame is shown, from the sprite JSON's "frame_duration"
        float frameDuration = 0.1f;
        // false for one-shot effects (explosions); the entity is removed when done
        bool loop = true;
        bool finished = false;
        float elapsed = 0.f;
        // the sheet's normal map (same layout), for lighting; nullptr = drawn flat
        const sf::Texture* normalMap = nullptr;
        // how strongly the normal map tilts the surface ("normal_depth")
        float normalDepth = 1.f;

        //TODO:
        //one sprite sheet
        //idle animation + movement animation

        AnimatedSprite(sf::Texture const& texture,
                       sf::IntRect const _rect,
                       int const _number_of_sprites,
                       std::optional<std::vector<int>> const& _order_of_sprites,
                       float const _frameDuration = 0.1f,
                       bool const _loop = true)
            : sprite(texture),
              rect(_rect),
              number_of_sprites(_number_of_sprites),
              order_of_sprites(_order_of_sprites),
              frameDuration(_frameDuration > 0.f ? _frameDuration : 0.1f),
              loop(_loop)
        {
            if (order_of_sprites && !order_of_sprites->empty()) {
                rect.position.x = rect.size.x * order_of_sprites->front();
            }
            sprite.setTextureRect(rect);
            sprite.setOrigin(sprite.getLocalBounds().getCenter());
        }

        // a one-frame "animation" showing a still sprite (an icon), in its colour
        static AnimatedSprite fromSprite(const sf::Sprite& still) {
            AnimatedSprite result(still.getTexture(), still.getTextureRect(), 1, std::nullopt);
            result.sprite.setColor(still.getColor());
            return result;
        }

        // a fresh copy that starts at the first frame
        [[nodiscard]] AnimatedSprite createInstance() const {
            AnimatedSprite copy(sprite.getTexture(), rect, number_of_sprites, order_of_sprites, frameDuration, loop);
            copy.normalMap = normalMap;
            copy.normalDepth = normalDepth;
            return copy;
        }

        // Advances by simulation time; called from AnimationSystem every fixed step.
        void update(const float deltaTime) {
            if (finished || number_of_sprites <= 1 ||
                (order_of_sprites && order_of_sprites->empty())) {
                return;
            }
            elapsed += deltaTime;
            while (elapsed >= frameDuration && !finished) {
                elapsed -= frameDuration;
                advanceFrame();
            }
        }

    private:
        void advanceFrame() {
            if (!order_of_sprites.has_value()) {
                if (rect.position.x >= rect.size.x * (number_of_sprites - 1)) {
                    if (!loop) { finished = true; return; }
                    rect.position.x = 0;
                } else {
                    rect.position.x += rect.size.x;
                }
            } else {
                auto const& vec = order_of_sprites.value();
                if (i + 1 >= static_cast<int>(vec.size())) {
                    if (!loop) { finished = true; return; }
                    i = 0;
                } else {
                    i++;
                }
                rect.position.x = rect.size.x * vec[i];
            }
            sprite.setTextureRect(rect);
        }
    };
}

#endif //METEORSHIP_ANIMATEDSPRITE_H
