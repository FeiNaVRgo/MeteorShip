#ifndef METEORSHIP_STARFIELD_H
#define METEORSHIP_STARFIELD_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/View.hpp>

namespace ms::graphics {
    // Endless background of stars in a few parallax layers, so camera movement is
    // visible. Each layer is one tile of random points repeated across the view;
    // far layers scroll slower than the camera, the nearest one moves with the world.
    class Starfield {
        struct Layer {
            sf::VertexArray stars;
            float parallax; // 1 = moves with the world, smaller = further away
        };

        static constexpr float TileSize = 512.f;
        std::vector<Layer> layers;

    public:
        explicit Starfield(const unsigned seed = 1337) {
            struct LayerSpec {
                std::size_t count;
                float parallax;
                std::uint8_t brightness;
            };
            constexpr LayerSpec specs[] = {
                {90, 0.25f, 80},
                {55, 0.5f, 150},
                {25, 0.8f, 230},
            };

            std::mt19937 random(seed);
            std::uniform_real_distribution<float> coordinate(0.f, TileSize);
            for (const auto& spec : specs) {
                Layer layer{sf::VertexArray(sf::PrimitiveType::Points, spec.count), spec.parallax};
                for (std::size_t i = 0; i < spec.count; ++i) {
                    layer.stars[i].position = {coordinate(random), coordinate(random)};
                    layer.stars[i].color = sf::Color(spec.brightness, spec.brightness, spec.brightness);
                }
                layers.push_back(std::move(layer));
            }
        }

        // Draws with the target's current view; pass the same view as `camera`.
        void draw(sf::RenderTarget& target, const sf::View& camera) const {
            const auto viewSize = camera.getSize();
            const auto viewTopLeft = camera.getCenter() - viewSize / 2.f;

            for (const auto& layer : layers) {
                // shifting the layer by this much makes it scroll at `parallax` times
                // the camera's speed
                const sf::Vector2f shift = camera.getCenter() * (1.f - layer.parallax);
                const sf::Vector2f visibleTopLeft = viewTopLeft - shift;

                const auto firstX = static_cast<int>(std::floor(visibleTopLeft.x / TileSize));
                const auto firstY = static_cast<int>(std::floor(visibleTopLeft.y / TileSize));
                const auto lastX = static_cast<int>(std::floor((visibleTopLeft.x + viewSize.x) / TileSize));
                const auto lastY = static_cast<int>(std::floor((visibleTopLeft.y + viewSize.y) / TileSize));

                for (int y = firstY; y <= lastY; ++y) {
                    for (int x = firstX; x <= lastX; ++x) {
                        sf::RenderStates states;
                        states.transform.translate(
                            shift + sf::Vector2f(static_cast<float>(x) * TileSize,
                                                 static_cast<float>(y) * TileSize));
                        target.draw(layer.stars, states);
                    }
                }
            }
        }
    };
}

#endif //METEORSHIP_STARFIELD_H
