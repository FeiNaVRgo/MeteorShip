#ifndef METEORSHIP_STARFIELD_H
#define METEORSHIP_STARFIELD_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <random>
#include <unordered_map>
#include <vector>

#include <SFML/Graphics/BlendMode.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/RenderTexture.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/VertexArray.hpp>
#include <SFML/Graphics/VertexBuffer.hpp>
#include <SFML/Graphics/View.hpp>

#include "engine/Graphics/ShaderEffect.h"
#include "engine/Utility/Math.h"

namespace ms::graphics {
    // The endless background of space behind the world.
    //
    // With a sky shader (look.json's "sky", normally assets/shaders/sky/starry_sky.frag; see
    // SHADERS.md) the sky comes in two parts:
    //   - the smooth light (galaxy band, dust, nebulae, far galaxies): the shader draws it into
    //     a texture a quarter of the screen's size, one of HazeStrips strips each frame (it is
    //     far away and moves slowly), and that texture is added onto the scene stretched;
    //   - the stars, StarLayers below: each layer is a grid of cells with at most one star in
    //     each, made here from a hash of the cell (points, or small squares for stars with a
    //     cross or a glow) a tile at a time, and drawn through the same shader, which decides
    //     from the haze whether each one shows and how it looks. A layer's visible tiles sit
    //     together in one buffer on the GPU, drawn in one call and made again only when
    //     another row or column of tiles comes into view.
    // Every layer moves in whole pixels, so the stars stay crisp. The scene's alpha stays 0, so
    // the composite still treats all of it as empty space. Drawn this way the sky costs about as
    // much as a few sprites, where shading every pixel cost milliseconds on integrated GPUs.
    //
    // Without a sky shader (no "sky", or it failed to compile): a few parallax layers of plain
    // points, each one tile of random points repeated across the view.
    class Starfield {
    public:
        // One layer of the sky shader's stars, nearest last. The shader gets these as its
        // layer* uniforms.
        struct StarLayer {
            float depth;             // how fast it scrolls with the camera (1: with the world)
            float cell;              // px, whole; at most one star in each cell this size
            float chance;            // the share of cells with a star in empty space
            float crowd;             // 0..1: how much the galaxy band packs them (and its dust hides them)
            float cap;               // the most cells with a star however packed; this many are made
            sf::Vector2f brightness; // the faintest and the brightest; most are faint
            float arms;              // px the cross of the brightest reaches (0: single pixels)
            float halo;              // px of soft glow around each (0: none)
            float flicker;           // how much they breathe (times the shader's `twinkle`)
            // px of the layer in one tile of stars: small for a dense layer (fewer stars made
            // off screen for the GPU to go through), big for a sparse one (fewer draws)
            float tile;
        };
        static constexpr StarLayer StarLayers[] = {
            // too far to tell apart: a fine dust of dim points, thick in the band
            {0.05f, 5.f, 0.05f, 1.f, 0.35f, {0.06f, 0.22f}, 0.f, 0.f, 0.f, 512.f},
            {0.1f, 11.f, 0.12f, 1.f, 0.6f, {0.12f, 0.42f}, 0.f, 0.f, 0.f, 1024.f},
            // the ones that stand out, the brighter with a cross
            {0.2f, 31.f, 0.3f, 0.5f, 0.9f, {0.2f, 0.75f}, 1.f, 0.f, 0.3f, 1024.f},
            {0.38f, 83.f, 0.32f, 0.f, 0.9f, {0.35f, 1.f}, 2.f, 0.f, 0.6f, 1024.f},
            // a few near and bright, with a long cross and a soft glow
            {0.6f, 241.f, 0.3f, 0.f, 0.9f, {0.6f, 1.3f}, 4.f, 3.5f, 1.f, 1024.f},
        };

    private:
        struct Layer {
            sf::VertexArray stars;
            float parallax; // 1 = moves with the world, smaller = further away
        };

        static constexpr float TileSize = 512.f;
        // the sky shader's smooth light is drawn at 1 / HazeDivisor of the screen's size ...
        static constexpr unsigned HazeDivisor = 4;
        // ... and one of this many horizontal strips of it is redrawn each frame
        static constexpr unsigned HazeStrips = 4;
        // the sky shader's value noise reads random bytes from a texture this size
        static constexpr unsigned NoiseSize = 256;

        struct TileKey {
            int layer;
            int x;
            int y;
            bool operator==(const TileKey&) const = default;
        };
        struct TileKeyHash {
            std::size_t operator()(const TileKey& key) const {
                const std::uint64_t xy = static_cast<std::uint64_t>(static_cast<std::uint32_t>(key.x)) << 32u |
                                         static_cast<std::uint32_t>(key.y);
                return std::hash<std::uint64_t>{}(xy * 31u + static_cast<std::uint64_t>(key.layer));
            }
        };
        // a tile's stars, in px from its corner
        using StarTile = std::vector<sf::Vertex>;
        // A layer's visible tiles, firstX..lastX by firstY..lastY, in one buffer: each
        // tile's stars moved to where it lies from the first one's corner.
        struct LayerStars {
            sf::VertexBuffer buffer;
            std::size_t count = 0;
            int firstX = 0;
            int firstY = 0;
            int lastX = -1;
            int lastY = -1;
        };

        std::vector<Layer> layers;
        sf::RenderTexture haze;
        unsigned nextStrip = 0;
        bool hazeReady = false; // false: the next frame draws all of it (it was just made)
        // bound as the shader's `haze` while it draws into `haze` itself, so the texture it
        // writes is never also bound for reading
        sf::Texture blank;
        sf::Texture noise;
        std::unordered_map<TileKey, StarTile, TileKeyHash> starTiles;
        std::array<LayerStars, std::size(StarLayers)> layerStars;
        std::vector<sf::Vertex> merging; // kept between rebuilds, so they don't allocate
        std::uint32_t starSeed = 0;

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
            (void) blank.loadFromImage(sf::Image({1, 1}, sf::Color::Black));
            sf::Image randomBytes({NoiseSize, NoiseSize});
            for (unsigned y = 0; y < NoiseSize; ++y) {
                for (unsigned x = 0; x < NoiseSize; ++x) {
                    const auto h = pcg4d({x, y, 0x5EEDu, 0u});
                    const auto byte = [&](const std::size_t i) { return static_cast<std::uint8_t>(h[i] >> 24u); };
                    randomBytes.setPixel({x, y}, sf::Color(byte(0), byte(1), byte(2), byte(3)));
                }
            }
            if (noise.loadFromImage(randomBytes)) {
                noise.setRepeated(true);
                noise.setSmooth(true);
            }
        }

        // Draws the sky into `target`, whose view must be `camera`. `sky` is the sky shader
        // with look.json's uniforms (nullptr: the plain points); `time` is the shaders' clock
        // and `seed` picks which part of the sky this run sees.
        void draw(sf::RenderTarget& target, const sf::View& camera, const engine::graphics::ShaderEffect* sky,
                  const float time, const std::uint64_t seed) {
            if (sky && sky->shader && drawSky(target, camera, *sky, time, seed)) return;
            drawPoints(target, camera);
        }

    private:
        // adds colour onto the scene and leaves its alpha (0: empty space) alone
        static sf::BlendMode addKeepingAlpha() {
            return {sf::BlendMode::Factor::One, sf::BlendMode::Factor::One, sf::BlendMode::Equation::Add,
                    sf::BlendMode::Factor::Zero, sf::BlendMode::Factor::One, sf::BlendMode::Equation::Add};
        }

        // PCG-style 4D integer hash, as the shader library's pcg4d (Jarzynski and Olano, JCGT 2020)
        static std::array<std::uint32_t, 4> pcg4d(std::array<std::uint32_t, 4> v) {
            for (auto& x : v) x = x * 1664525u + 1013904223u;
            v[0] += v[1] * v[3];
            v[1] += v[2] * v[0];
            v[2] += v[0] * v[1];
            v[3] += v[1] * v[2];
            for (auto& x : v) x ^= x >> 16u;
            v[0] += v[1] * v[3];
            v[1] += v[2] * v[0];
            v[2] += v[0] * v[1];
            v[3] += v[1] * v[2];
            return v;
        }
        static float unit(const std::uint32_t h) { return static_cast<float>(h >> 8u) * (1.f / 16777216.f); }

        static int cellsPerTile(const StarLayer& layer) {
            return std::max(1, static_cast<int>(std::ceil(layer.tile / layer.cell)));
        }
        // px a star's square reaches past its own pixel (0: it is a single point)
        static float starReach(const StarLayer& layer) { return std::max(layer.arms, std::ceil(3.f * layer.halo)); }

        // The stars of one tile of a layer. Each vertex colour carries a star's four random
        // numbers (brightness, colour, whether it shows, when it breathes); the texture
        // coordinates say how far each corner is from the star's pixel, so the shader can
        // draw its cross. Positions are in px from the tile's corner.
        [[nodiscard]] StarTile makeTile(const int layerIndex, const int tileX, const int tileY) const {
            const StarLayer& layer = StarLayers[layerIndex];
            const int cells = cellsPerTile(layer);
            const float margin = std::max(layer.arms + 1.f, std::ceil(3.f * layer.halo));
            const float reach = starReach(layer);
            const bool points = reach <= 0.f;
            const std::uint32_t salt = starSeed * 8u + static_cast<std::uint32_t>(layerIndex);

            std::vector<sf::Vertex> vertices;
            for (int j = 0; j < cells; ++j) {
                for (int i = 0; i < cells; ++i) {
                    const auto x = static_cast<std::uint32_t>(tileX * cells + i);
                    const auto y = static_cast<std::uint32_t>(tileY * cells + j);
                    const auto h = pcg4d({x, y, salt, 0x51EDu});
                    const float shows = unit(h[0]);
                    if (shows >= layer.cap) continue;
                    const auto at = pcg4d({x, y, salt, 0xA77Au});
                    const sf::Vector2f star{
                        static_cast<float>(i) * layer.cell + std::floor(margin + unit(at[0]) * (layer.cell - 2.f * margin)),
                        static_cast<float>(j) * layer.cell + std::floor(margin + unit(at[1]) * (layer.cell - 2.f * margin))};
                    const auto showsByte = static_cast<std::uint8_t>(std::min(255.f, shows / layer.cap * 256.f));
                    const sf::Color data(static_cast<std::uint8_t>(h[1] >> 24u), static_cast<std::uint8_t>(h[2] >> 24u),
                                         showsByte, static_cast<std::uint8_t>(h[3] >> 24u));
                    if (points) {
                        vertices.push_back({star + sf::Vector2f{0.5f, 0.5f}, data, {0.5f, 0.5f}});
                        continue;
                    }
                    // a square over the star's pixel and `reach` px around it
                    const sf::Vector2f low = star - sf::Vector2f{reach, reach};
                    const sf::Vector2f high = star + sf::Vector2f{reach + 1.f, reach + 1.f};
                    const sf::Vertex a{low, data, {-reach, -reach}};
                    const sf::Vertex b{{high.x, low.y}, data, {reach + 1.f, -reach}};
                    const sf::Vertex c{{low.x, high.y}, data, {-reach, reach + 1.f}};
                    const sf::Vertex d{high, data, {reach + 1.f, reach + 1.f}};
                    vertices.insert(vertices.end(), {a, b, c, b, d, c});
                }
            }
            return vertices;
        }

        // Puts the layer's tiles firstX..lastX by firstY..lastY into its buffer, making the
        // ones it doesn't have yet, and lets go of its tiles more than one away from them.
        void gatherLayer(const int layerIndex, const int firstX, const int lastX, const int firstY, const int lastY) {
            const StarLayer& layer = StarLayers[layerIndex];
            const float span = static_cast<float>(cellsPerTile(layer)) * layer.cell;
            merging.clear();
            for (int y = firstY; y <= lastY; ++y) {
                for (int x = firstX; x <= lastX; ++x) {
                    auto found = starTiles.find({layerIndex, x, y});
                    if (found == starTiles.end()) found = starTiles.emplace(TileKey{layerIndex, x, y}, makeTile(layerIndex, x, y)).first;
                    const sf::Vector2f offset{static_cast<float>(x - firstX) * span, static_cast<float>(y - firstY) * span};
                    for (sf::Vertex vertex : found->second) {
                        vertex.position += offset;
                        merging.push_back(vertex);
                    }
                }
            }
            std::erase_if(starTiles, [&](const auto& entry) {
                const TileKey& key = entry.first;
                return key.layer == layerIndex &&
                       (key.x < firstX - 1 || key.x > lastX + 1 || key.y < firstY - 1 || key.y > lastY + 1);
            });

            LayerStars& stars = layerStars[layerIndex];
            stars = {.firstX = firstX, .firstY = firstY, .lastX = lastX, .lastY = lastY};
            if (merging.empty()) return;
            stars.buffer = sf::VertexBuffer(starReach(layer) <= 0.f ? sf::PrimitiveType::Points : sf::PrimitiveType::Triangles,
                                            sf::VertexBuffer::Usage::Static);
            if (stars.buffer.create(merging.size()) && stars.buffer.update(merging.data())) stars.count = merging.size();
        }

        bool drawSky(sf::RenderTarget& target, const sf::View& camera, const engine::graphics::ShaderEffect& sky,
                     const float time, const std::uint64_t seed) {
            const sf::Vector2u size = target.getSize();
            const sf::Vector2u hazeSize{(size.x + HazeDivisor - 1) / HazeDivisor, (size.y + HazeDivisor - 1) / HazeDivisor};
            if (haze.getSize() != hazeSize) {
                if (!haze.resize(hazeSize)) return false;
                haze.setSmooth(true);
                hazeReady = false;
            }
            const sf::Vector2f screen(size);
            // the screen pixels the haze texture covers (a little more than the screen when
            // its size isn't a multiple of HazeDivisor)
            const sf::Vector2f extent(sf::Vector2u{hazeSize.x * HazeDivisor, hazeSize.y * HazeDivisor});

            sky.apply(time);
            sky.setIfUsed("resolution", screen);
            sky.setIfUsed("camera", camera.getCenter());
            sky.setIfUsed("seed", static_cast<float>(seed % 4096));
            sky.setIfUsed("hazeExtent", extent);
            sky.setIfUsed("noise", noise);

            // the smooth light, small; every texel's coordinates are the screen pixel it stands for
            sky.setIfUsed("stage", 0);
            sky.setIfUsed("haze", blank);
            sf::View hazeView = engine::utility::pixelView(sf::Vector2f(hazeSize));
            if (hazeReady) {
                constexpr float strip = 1.f / static_cast<float>(HazeStrips);
                hazeView.setScissor(sf::FloatRect({0.f, static_cast<float>(nextStrip) * strip}, {1.f, strip}));
                nextStrip = (nextStrip + 1) % HazeStrips;
            }
            hazeReady = true;
            haze.setView(hazeView);
            sf::VertexArray square(sf::PrimitiveType::TriangleStrip, 4);
            const sf::Vector2f corners[4] = {{0.f, 0.f}, {1.f, 0.f}, {0.f, 1.f}, {1.f, 1.f}};
            for (std::size_t i = 0; i < 4; ++i) {
                square[i] = sf::Vertex{{corners[i].x * static_cast<float>(hazeSize.x), corners[i].y * static_cast<float>(hazeSize.y)},
                                       sf::Color::White, {corners[i].x * extent.x, corners[i].y * extent.y}};
            }
            sf::RenderStates states;
            states.shader = sky.shader;
            states.blendMode = sf::BlendNone;
            haze.draw(square, states);
            haze.display();

            const sf::View previous = target.getView();
            target.setView(engine::utility::pixelView(screen));
            sf::Sprite light(haze.getTexture());
            light.setScale({static_cast<float>(HazeDivisor), static_cast<float>(HazeDivisor)});
            target.draw(light, sf::RenderStates(addKeepingAlpha()));
            drawStars(target, camera, sky, seed);
            target.setView(previous);
            return true;
        }

        // the stars, a draw call a layer, through the sky shader; the target's view is the screen's pixels
        void drawStars(sf::RenderTarget& target, const sf::View& camera, const engine::graphics::ShaderEffect& sky,
                       const std::uint64_t seed) {
            const auto newSeed = static_cast<std::uint32_t>(seed ^ (seed >> 32u));
            if (newSeed != starSeed) {
                starTiles.clear();
                layerStars = {};
                starSeed = newSeed;
            }
            sky.setIfUsed("stage", 1);
            sky.setIfUsed("haze", haze.getTexture());
            const sf::Vector2f screen(target.getSize());
            sf::RenderStates states;
            states.shader = sky.shader;
            states.blendMode = addKeepingAlpha();

            for (int index = 0; index < static_cast<int>(std::size(StarLayers)); ++index) {
                const StarLayer& layer = StarLayers[index];
                sky.setIfUsed("layerChance", layer.chance);
                sky.setIfUsed("layerCrowd", layer.crowd);
                sky.setIfUsed("layerCap", layer.cap);
                sky.setIfUsed("layerBright", layer.brightness);
                sky.setIfUsed("layerArms", layer.arms);
                sky.setIfUsed("layerHalo", layer.halo);
                sky.setIfUsed("layerFlicker", layer.flicker);
                sky.setIfUsed("layerIndex", index);

                // the layer's pixel at the screen's top-left corner: whole, so the stars stay
                // on whole pixels (in double: far from the start, camera * depth is large)
                const double baseX = std::floor(static_cast<double>(camera.getCenter().x) * layer.depth + 0.5) -
                                     std::floor(screen.x / 2.f);
                const double baseY = std::floor(static_cast<double>(camera.getCenter().y) * layer.depth + 0.5) -
                                     std::floor(screen.y / 2.f);
                const double span = cellsPerTile(layer) * static_cast<double>(layer.cell);
                const double reach = starReach(layer);
                const int firstX = static_cast<int>(std::floor((baseX - reach) / span));
                const int lastX = static_cast<int>(std::floor((baseX + screen.x + reach) / span));
                const int firstY = static_cast<int>(std::floor((baseY - reach) / span));
                const int lastY = static_cast<int>(std::floor((baseY + screen.y + reach) / span));
                LayerStars& stars = layerStars[index];
                if (stars.firstX != firstX || stars.lastX != lastX || stars.firstY != firstY || stars.lastY != lastY) {
                    gatherLayer(index, firstX, lastX, firstY, lastY);
                }
                if (stars.count == 0) continue;
                states.transform = sf::Transform::Identity;
                states.transform.translate({static_cast<float>(firstX * span - baseX), static_cast<float>(firstY * span - baseY)});
                target.draw(stars.buffer, 0, stars.count, states);
            }
        }

        void drawPoints(sf::RenderTarget& target, const sf::View& camera) const {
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
