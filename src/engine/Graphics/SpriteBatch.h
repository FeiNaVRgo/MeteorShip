#ifndef METEORSHIP_SPRITEBATCH_H
#define METEORSHIP_SPRITEBATCH_H

// Gathers what would be many small draws into one render target, so it goes out in a few
// draw calls. Pieces (sprites, shapes) go in as triangles already placed in the world,
// in the order they are added. Consecutive pieces with the same key (whatever a draw call
// can't change halfway, such as the texture and blend mode) are drawn in one call. The
// order inside the target stays the same, so the picture is the same as drawing each
// piece in turn.
//
// Why: drawing every sprite on its own, and moving between the objects, normals and
// emissive targets for each one, took 1.7 ms of a 6.5 ms frame in a fight with 20
// enemies (RelWithDebInfo, 2026-12-10). Most of that was the driver's work per call and
// per target switch.
//
// A piece drawn through a shader whose uniforms are its own (an entity's hit flash) has
// a key no other piece shares (SpriteKey::piece), and the caller sets its uniforms in
// draw()'s statesFor, right before it goes out: see SpriteRenderSystem. Lines and points
// can't join the triangles, so they are drawn on their own after the batch so far.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <vector>

#include <SFML/Graphics/BlendMode.hpp>
#include <SFML/Graphics/PrimitiveType.hpp>
#include <SFML/Graphics/RenderStates.hpp>
#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/Graphics/Transform.hpp>
#include <SFML/Graphics/Vertex.hpp>
#include <SFML/Graphics/VertexArray.hpp>

namespace ms::engine::graphics {
    // The quad sf::Sprite draws for `sprite`, in `color`, in the sprite's own coordinates
    // (place it with transform * sprite.getTransform()), as a triangle strip: top left,
    // bottom left, top right, bottom right. textureScale: how many times bigger the
    // texture it is drawn from is than the sprite's own (AssetManager::fineTexture's
    // copies are FineScale times bigger).
    [[nodiscard]] inline std::array<sf::Vertex, 4> spriteQuad(const sf::Sprite& sprite, const sf::Color color,
                                                              const float textureScale = 1.f) {
        const sf::FloatRect rect(sprite.getTextureRect());
        const sf::Vector2f size{std::abs(rect.size.x), std::abs(rect.size.y)};
        const float left = rect.position.x * textureScale;
        const float top = rect.position.y * textureScale;
        const float right = (rect.position.x + rect.size.x) * textureScale;
        const float bottom = (rect.position.y + rect.size.y) * textureScale;
        return {sf::Vertex{{0.f, 0.f}, color, {left, top}}, sf::Vertex{{0.f, size.y}, color, {left, bottom}},
                sf::Vertex{{size.x, 0.f}, color, {right, top}}, sf::Vertex{size, color, {right, bottom}}};
    }

    // The key for sprites and shapes: the texture (nullptr: untextured), the blend mode
    // and the shader. A piece through a shader with uniforms of its own also has a
    // `piece` number of its own (the caller's, to find them by), so it is drawn alone.
    struct SpriteKey {
        const sf::Texture* texture = nullptr;
        sf::BlendMode blendMode = sf::BlendAlpha;
        const sf::Shader* shader = nullptr;
        std::uint32_t piece = 0;

        bool operator==(const SpriteKey&) const = default;

        [[nodiscard]] sf::RenderStates states() const {
            sf::RenderStates states;
            states.texture = texture;
            states.blendMode = blendMode;
            states.shader = shader;
            return states;
        }
    };

    template<typename Key = SpriteKey>
    class SpriteBatch {
    public:
        // the primitive types addShape takes; lines and points have to be drawn on their own
        [[nodiscard]] static constexpr bool joins(const sf::PrimitiveType type) {
            return type == sf::PrimitiveType::Triangles || type == sf::PrimitiveType::TriangleStrip ||
                   type == sf::PrimitiveType::TriangleFan;
        }

        // `sprite` as sf::Sprite would draw it (see spriteQuad), placed by `transform`
        // and then the sprite's own transform. The key's texture is what it is read from.
        void addSprite(const Key& key, const sf::Sprite& sprite, const sf::Transform& transform, const sf::Color color,
                       const float textureScale = 1.f) {
            const auto quad = spriteQuad(sprite, color, textureScale);
            const sf::Transform placed = transform * sprite.getTransform();
            sf::Vertex* out = append(key, 6);
            // the strip's two triangles: 0 1 2 and 1 2 3
            constexpr std::size_t order[6] = {0, 1, 2, 1, 2, 3};
            for (std::size_t i = 0; i < 6; ++i) {
                out[i] = quad[order[i]];
                out[i].position = placed.transformPoint(quad[order[i]].position);
            }
        }

        // A shape (joins(type) must hold) placed by `transform`, turned into separate
        // triangles. Returns the vertices it added, to recolour them; the span is good
        // until the next add.
        std::span<sf::Vertex> addShape(const Key& key, const sf::VertexArray& shape, const sf::Transform& transform) {
            const std::size_t count = shape.getVertexCount();
            if (count < 3 || !joins(shape.getPrimitiveType())) return {};
            const std::size_t added = shape.getPrimitiveType() == sf::PrimitiveType::Triangles ? count / 3 * 3 : (count - 2) * 3;
            sf::Vertex* out = append(key, added);
            const auto put = [&](const std::size_t at, const std::size_t from) {
                out[at] = shape[from];
                out[at].position = transform.transformPoint(shape[from].position);
            };
            switch (shape.getPrimitiveType()) {
                case sf::PrimitiveType::Triangles:
                    for (std::size_t i = 0; i < added; ++i) put(i, i);
                    break;
                case sf::PrimitiveType::TriangleStrip:
                    for (std::size_t i = 2; i < count; ++i) {
                        put((i - 2) * 3, i - 2);
                        put((i - 2) * 3 + 1, i - 1);
                        put((i - 2) * 3 + 2, i);
                    }
                    break;
                default: // a fan
                    for (std::size_t i = 2; i < count; ++i) {
                        put((i - 2) * 3, 0);
                        put((i - 2) * 3 + 1, i - 1);
                        put((i - 2) * 3 + 2, i);
                    }
                    break;
            }
            return {out, added};
        }

        // Draws everything added, in order, and empties the batch. statesFor(key) gives
        // the render states for a run of pieces with that key (it may also set shader
        // uniforms for it); their transform must stay the identity.
        template<typename StatesFor>
        void draw(sf::RenderTarget& target, StatesFor&& statesFor) {
            for (const Run& run : runs) {
                target.draw(vertices.data() + run.first, run.count, sf::PrimitiveType::Triangles, statesFor(run.key));
            }
            calls += runs.size();
            clear();
        }

        // the same with the key's own states()
        void draw(sf::RenderTarget& target) {
            draw(target, [](const Key& key) { return key.states(); });
        }

        [[nodiscard]] bool empty() const { return runs.empty(); }
        // what is waiting to be drawn, and in how many draw calls
        [[nodiscard]] std::span<const sf::Vertex> pendingVertices() const { return vertices; }
        [[nodiscard]] std::size_t pendingCalls() const { return runs.size(); }

        void clear() {
            vertices.clear();
            runs.clear();
        }

        // draw calls made since the last resetCalls(), for the F1 overlay
        [[nodiscard]] std::size_t drawCalls() const { return calls; }
        void resetCalls() { calls = 0; }

    private:
        struct Run {
            Key key;
            std::size_t first = 0;
            std::size_t count = 0;
        };

        // the storage stays between frames, so a frame like the last one allocates nothing
        std::vector<sf::Vertex> vertices;
        std::vector<Run> runs;
        std::size_t calls = 0;

        // room for `count` more vertices under `key`, joining the last run when it has
        // the same key
        sf::Vertex* append(const Key& key, const std::size_t count) {
            if (runs.empty() || !(runs.back().key == key)) runs.push_back({key, vertices.size(), 0});
            runs.back().count += count;
            vertices.resize(vertices.size() + count);
            return vertices.data() + vertices.size() - count;
        }
    };
}

#endif //METEORSHIP_SPRITEBATCH_H
