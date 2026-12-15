#ifndef METEORSHIP_SPRITERENDERSYSTEM_H
#define METEORSHIP_SPRITERENDERSYSTEM_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numbers>
#include <type_traits>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Assets/AssetManager.h"
#include "engine/ECS/System.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/DebugDraw.h"
#include "engine/Graphics/Drawable.h"
#include "engine/Graphics/RenderPipeline.h"
#include "engine/Graphics/ShaderEffects.h"
#include "engine/Graphics/SpriteBatch.h"
#include "engine/Physics/BoundingBox.h"
#include "engine/Physics/CollisionShape.h"
#include "engine/Physics/Hitbox.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/Spatial/ChunkMember.h"

namespace ms::engine::graphics {
    // Draws every Drawable onto the pixel grid (RenderPipeline.h), layer by layer
    // (Drawable::layer, lowest first), and with the world's debugDraw (F1) the bounding
    // boxes, collision outlines, hitboxes and the active chunks' quadtrees. Sprites are
    // drawn from their RotSprite copy when they have one (AssetManager::fineTexture), so
    // they turn cleanly on the grid.
    //
    // The grid's targets are filled in batches (SpriteBatch.h): every sprite and shape goes
    // into the objects, normals or emissive batch, and each batch goes out in a few draw
    // calls at the end, each target once. One drawn through its own shader (a material, a
    // hit flash) is a piece of the batch too, drawn alone with its uniforms set right
    // before it. F1 shows how many draw calls ("Draw calls").
    //
    // A game derives from it for what is its own: what it draws before the entities
    // (beforeEntities), how an entity looks this frame beyond its Drawable (adjustLook: a
    // hit flash, blinking), the entity state its shaders read (entityUniforms) and what it
    // draws over them (overlays: health bars).
    class SpriteRenderSystem : public ecs::System {
    public:
        using Batch = SpriteBatch<>;

        // how one entity is drawn this frame; adjustLook may change it
        struct EntityLook {
            sf::Color color;   // a sprite's colour; starts as the sprite's own
            float alpha = 1.f; // times the sprite's and every shape vertex's opacity; below 1 a shape doesn't glow
            float glow = 0.f;  // a sprite's brightness in the glow buffer; starts as Drawable::glow
        };

    protected:
        // Before any entity: what lies on space itself (MeteorShip: gravity lenses).
        virtual void beforeEntities(World&) {}

        // How the entity looks this frame beyond its Drawable.
        virtual void adjustLook(ecs::ECS&, ecs::Entity, const Drawable&, EntityLook&) const {}

        // Sets the entity's state on the shader it is drawn with, after the effect's own
        // uniforms and the engine's (speed, velocity; see applyEntityUniforms). Only set what
        // the shader uses (ShaderEffect::usesUniform), and leave a value the effect gives itself.
        virtual void entityUniforms(ecs::ECS&, ecs::Entity, const ShaderEffect&) const {}

        // After every entity, into the objects batch (MeteorShip: health bars).
        virtual void overlays(World&, Batch&) {}

    private:
        static constexpr float FineScale = static_cast<float>(assets::AssetManager::FineScale);

        // a run of lit sprites' normals: their normal map, the texture that gives their
        // shape, and how strongly their bumps tilt the surface
        struct NormalKey {
            const sf::Texture* normals = nullptr;
            const sf::Texture* albedo = nullptr;
            float depth = 1.f;

            bool operator==(const NormalKey&) const = default;
        };

        // this frame's pieces for each grid target; kept as members so their storage
        // stays from frame to frame
        Batch objects;
        Batch emissive;
        SpriteBatch<NormalKey> normals;
        // entities drawn through their own shader this frame; a batch piece's SpriteKey::piece
        // is its index here
        std::vector<ecs::Entity> shaded;
        std::vector<int> layers;     // scratch: the layers drawn this frame, lowest first
        std::size_t pieces = 0;      // sprites and shapes drawn this frame
        std::size_t singleDraws = 0; // draw calls this frame outside the batches (lines, points)

        // The engine's part of an entity's state for its shader (SHADERS.md, "Entity state"),
        // each value only when the shader uses it:
        //   speed     px/s
        //   velocity  px/s, as vec2
        static void applyEntityUniforms(ecs::ECS& ecs, const ecs::Entity entity, const ShaderEffect& effect) {
            if (!effect.uses) return;
            if (effect.usesUniform("speed") || effect.usesUniform("velocity")) {
                const auto* body = ecs.tryGetComponent<physics::Rigidbody>(entity);
                const sf::Vector2f velocity = body ? body->velocity : sf::Vector2f{};
                if (effect.usesUniform("speed")) effect.setIfUsed("speed", velocity.length());
                if (effect.usesUniform("velocity")) effect.setIfUsed("velocity", velocity);
            }
        }

        // `color` with its RGB scaled by `brightness` (0..1)
        static sf::Color dimmed(const sf::Color color, const float brightness) {
            const auto scale = [brightness](const std::uint8_t channel) {
                return static_cast<std::uint8_t>(std::clamp(channel * brightness, 0.f, 255.f));
            };
            return {scale(color.r), scale(color.g), scale(color.b), color.a};
        }

        // The vertex colour normal_encode.frag reads an entity's turn from: its rotation
        // in red and green (16 bits of a full turn), blue 255 when it is mirrored, and
        // `alpha`. A flip of y is a flip of x plus half a turn.
        static sf::Color normalColor(const ecs::Transform& transform, const std::uint8_t alpha) {
            const sf::Vector2f scale = transform.getScale();
            const bool flipX = scale.x < 0.f;
            const bool flipY = scale.y < 0.f;
            float turn = transform.getRotation().asRadians() / (2.f * std::numbers::pi_v<float>) + (flipY ? 0.5f : 0.f);
            turn -= std::floor(turn);
            const auto bits = static_cast<std::uint32_t>(std::lround(turn * 65536.f)) & 0xFFFFu;
            return {static_cast<std::uint8_t>(bits >> 8), static_cast<std::uint8_t>(bits & 0xFFu),
                    static_cast<std::uint8_t>(flipX != flipY ? 255 : 0), alpha};
        }

        // An entity's shader readied for its piece: the effect's uniforms, then the
        // entity's state. Called right before the piece is drawn.
        void prepareShader(ecs::ECS& ecs, const ecs::Entity entity, const float time) const {
            const auto* effects = ecs.tryGetComponent<ShaderEffects>(entity);
            const auto* effect = effects ? effects->current() : nullptr;
            if (!effect || !effect->shader) return;
            effect->apply(time);
            applyEntityUniforms(ecs, entity, *effect);
            if (effect->uses) entityUniforms(ecs, entity, *effect);
        }

        // what a batch's run is drawn with; a shaded piece gets its entity's uniforms first
        [[nodiscard]] auto statesFor(ecs::ECS& ecs, const float time) const {
            return [this, &ecs, time](const SpriteKey& key) {
                if (key.shader && key.piece < shaded.size()) prepareShader(ecs, shaded[key.piece], time);
                return key.states();
            };
        }

        // A sprite into `batch`, from `fine` (its RotSprite copy) when it has one, through
        // `shader` (nullptr: none) as shaded piece number `piece`.
        static void putSprite(Batch& batch, const sf::Shader* shader, const std::uint32_t piece,
                              const sf::Sprite& sprite, const sf::Texture* fine, const sf::Transform& placed,
                              const sf::Color color, const sf::BlendMode blendMode) {
            const SpriteKey key{fine ? fine : &sprite.getTexture(), blendMode, shader, shader ? piece : 0};
            batch.addSprite(key, sprite, placed, color, fine ? FineScale : 1.f);
        }

        // A shape into `batch`, each vertex's colour passed through recolor (nullptr: kept
        // as it is), through `shader` as shaded piece number `piece`. Made of lines or
        // points (which can't join the triangles), it is drawn right away instead, into
        // target(), after what the batch holds so far.
        template<typename Target, typename Recolor = std::nullptr_t>
        void putShape(ecs::ECS& ecs, const float time, Batch& batch, Target&& target,
                      const sf::Shader* shader, const std::uint32_t piece, const sf::VertexArray& shape,
                      const sf::Transform& placed, const sf::BlendMode blendMode, Recolor recolor = nullptr) {
            constexpr bool keepColors = std::is_null_pointer_v<Recolor>;
            const SpriteKey key{nullptr, blendMode, shader, shader ? piece : 0};
            if (Batch::joins(shape.getPrimitiveType())) {
                const auto added = batch.addShape(key, shape, placed);
                if constexpr (!keepColors) {
                    for (sf::Vertex& vertex : added) recolor(vertex.color);
                }
                return;
            }
            sf::RenderTarget& into = target();
            batch.draw(into, statesFor(ecs, time));
            sf::RenderStates states = statesFor(ecs, time)(key);
            states.transform = placed;
            if constexpr (keepColors) {
                into.draw(shape, states);
            } else {
                sf::VertexArray copy = shape;
                for (std::size_t i = 0; i < copy.getVertexCount(); ++i) recolor(copy[i].color);
                into.draw(copy, states);
            }
            ++singleDraws;
        }

        // The sprite's normal map, turned with the entity, into the normals batch. With
        // RotSprite copies of both the sprite and its normal map, from those.
        void addNormals(const assets::AssetManager& assets, const float strength, const ecs::Transform& transform,
                        const AnimatedSprite& animated, const sf::Transform& placed, const std::uint8_t alpha) {
            const sf::Texture& albedo = animated.sprite.getTexture();
            const sf::Texture* fineAlbedo = assets.fineTexture(albedo);
            const sf::Texture* fineNormals = fineAlbedo ? assets.fineTexture(*animated.normalMap) : nullptr;
            const NormalKey key{fineNormals ? fineNormals : animated.normalMap, fineNormals ? fineAlbedo : &albedo,
                                animated.normalDepth * strength};
            normals.addSprite(key, animated.sprite, placed, normalColor(transform, alpha), fineNormals ? FineScale : 1.f);
        }

        // the normals batch into the normal buffer, each run through the encoder with its
        // own textures and depth
        void drawNormals(RenderPipeline& pipeline) {
            sf::Shader* encoder = pipeline.normalEncoder();
            UniformTable* uniforms = pipeline.normalEncoderUniforms();
            setUniform(*encoder, uniforms, "source", sf::Shader::CurrentTexture);
            normals.draw(pipeline.normals(), [encoder, uniforms](const NormalKey& key) {
                setUniform(*encoder, uniforms, "albedo", *key.albedo);
                setUniform(*encoder, uniforms, "depth", key.depth);
                sf::RenderStates states;
                states.texture = key.normals;
                states.shader = encoder;
                return states;
            });
        }

        // the layers the awake Drawables are on, lowest first
        void collectLayers(ecs::ECS& ecs) {
            layers.clear();
            ecs.view<Drawable>(ecs::exclude<spatial::Dormant>).each([this](const ecs::Entity, const Drawable& drawable) {
                if (std::ranges::find(layers, drawable.layer) == layers.end()) layers.push_back(drawable.layer);
            });
            std::ranges::sort(layers);
        }

        // Every Drawable on that layer into the objects batch. Glowing ones (Drawable::glow,
        // or EntityLook::glow) go a second time into the emissive batch, which is what
        // blooms. An entity with ShaderEffects is drawn (both times) through its current
        // shader. Sprites that don't glow add their normals for lighting.
        void drawEntities(RenderPipeline& pipeline, const assets::AssetManager& assets, ecs::ECS& ecs, const int layer) {
            // asked for only when a line or point shape needs drawing at once: emissive()
            // marks the frame as glowing (RenderPipeline skips the bloom otherwise)
            const auto objectTarget = [&pipeline]() -> sf::RenderTarget& { return pipeline.objects(); };
            const auto emissiveTarget = [&pipeline]() -> sf::RenderTarget& { return pipeline.emissive(); };
            const float time = pipeline.time();
            const bool lit = pipeline.usingNormals();
            const float strength = std::clamp(pipeline.settings.normalStrength, 0.f, 2.f);
            ecs.view<ecs::Transform, Drawable>(ecs::exclude<spatial::Dormant>).each(
                [&](const ecs::Entity entity, const ecs::Transform& transform, const Drawable& drawable) {
                    if (drawable.layer != layer) return;
                    const sf::Transform& placed = transform.getTransform();
                    const sf::Shader* shader = nullptr;
                    const auto piece = static_cast<std::uint32_t>(shaded.size());
                    if (const auto* effects = ecs.tryGetComponent<ShaderEffects>(entity)) {
                        if (const auto* effect = effects->current(); effect && effect->shader) {
                            // its uniforms are set when its pieces are drawn (statesFor)
                            shaded.push_back(entity);
                            shader = effect->shader;
                        }
                    }
                    const float glow = std::clamp(drawable.glow, 0.f, RenderPipeline::GlowHeadroom);
                    EntityLook look{.color = drawable.sprite ? drawable.sprite->sprite.getColor() : sf::Color::White,
                                    .alpha = 1.f,
                                    .glow = glow};
                    adjustLook(ecs, entity, drawable, look);
                    if (drawable.vertices) {
                        ++pieces;
                        // a see-through shape (scrap blinking before it vanishes) doesn't glow
                        if (look.alpha < 1.f) {
                            const float alpha = std::max(look.alpha, 0.f);
                            putShape(ecs, time, objects, objectTarget, shader, piece, *drawable.vertices, placed, sf::BlendAlpha,
                                     [alpha](sf::Color& color) { color.a = static_cast<std::uint8_t>(color.a * alpha); });
                        } else {
                            putShape(ecs, time, objects, objectTarget, shader, piece, *drawable.vertices, placed, sf::BlendAlpha);
                            if (glow > 0.f) {
                                // shapes have no tint to scale, so their colours are dimmed
                                putShape(ecs, time, emissive, emissiveTarget, shader, piece, *drawable.vertices, placed,
                                         sf::BlendAdd,
                                         [glow](sf::Color& color) { color = dimmed(color, glow / RenderPipeline::GlowHeadroom); });
                            }
                        }
                    }
                    if (!drawable.sprite) return;
                    ++pieces;
                    const auto& sprite = drawable.sprite->sprite;
                    sf::Color color = look.color;
                    color.a = static_cast<std::uint8_t>(std::clamp(look.color.a * look.alpha, 0.f, 255.f));
                    const sf::Texture* fine = assets.fineTexture(sprite.getTexture());
                    putSprite(objects, shader, piece, sprite, fine, placed, color, sf::BlendAlpha);
                    // light sources (anything that glows of itself) aren't shaded
                    if (lit && glow <= 0.f && drawable.sprite->normalMap) {
                        addNormals(assets, strength, transform, *drawable.sprite, placed, color.a);
                    }
                    const float brightness = std::clamp(look.glow, 0.f, RenderPipeline::GlowHeadroom);
                    if (brightness > 0.f) {
                        // overlapping bullets add up
                        putSprite(emissive, shader, piece, sprite, fine, placed,
                                  dimmed(color, brightness / RenderPipeline::GlowHeadroom), sf::BlendAdd);
                    }
                });
        }

        // The active chunks framed in cyan (everything on screen is in one).
        static void drawChunks(sf::RenderTarget& target, const spatial::SpatialIndex& index) {
            const auto& grid = index.grid();
            sf::VertexArray frames(sf::PrimitiveType::Triangles);
            index.forEachChunk([&](const spatial::ChunkCoord chunk, const spatial::Quadtree&) {
                appendRectBorder(frames, grid.boundsOf(chunk), 2.f, sf::Color(70, 210, 255));
            });
            if (frames.getVertexCount() > 0) target.draw(frames);
        }

        static void drawDebug(sf::RenderTarget& target, World& world) {
            auto& ecs = world.getECS();
            world.getSpatialIndex().forEachNode([&target](const sf::FloatRect& bounds, auto) {
                drawRectOutline(target, bounds, sf::Color::Red);
            });
            drawChunks(target, world.getSpatialIndex());
            ecs.view<physics::BoundingBox>().each([&target](ecs::Entity, const physics::BoundingBox& box) {
                drawRectOutline(target, box.bounds, sf::Color::Green);
            });
            ecs.view<physics::CollisionShape, ecs::Transform>().each(
                [&target](ecs::Entity, const physics::CollisionShape& shape, const ecs::Transform& transform) {
                    drawOutline(target, shape.getVertices(), sf::Color::Yellow, sf::RenderStates(transform.getTransform()));
                });
            ecs.view<physics::Hitbox, ecs::Transform>().each(
                [&target](ecs::Entity, const physics::Hitbox& hitbox, const ecs::Transform& transform) {
                    for (const auto& box : hitbox.rectangles) {
                        drawOutline(target, box.corners(), sf::Color::Magenta, sf::RenderStates(transform.getTransform()));
                    }
                });
        }

    public:
        void render() override {
            auto& world = getWorld();
            auto& pipeline = world.getRenderPipeline();
            const auto& assets = world.service<assets::AssetManager>();
            auto& ecs = world.getECS();
            pieces = 0;
            singleDraws = 0;
            shaded.clear();
            objects.resetCalls();
            emissive.resetCalls();
            normals.resetCalls();
            beforeEntities(world);
            collectLayers(ecs);
            for (const int layer : layers) drawEntities(pipeline, assets, ecs, layer);
            overlays(world, objects);
            // each target once, with everything batched for it in the order it came; the
            // emissive one only when something glows, so the bloom can be skipped
            objects.draw(pipeline.objects(), statesFor(ecs, pipeline.time()));
            if (world.debugDraw) drawDebug(pipeline.objects(), world);
            if (!normals.empty()) drawNormals(pipeline);
            if (!emissive.empty()) emissive.draw(pipeline.emissive(), statesFor(ecs, pipeline.time()));
            const std::size_t calls = objects.drawCalls() + emissive.drawCalls() + normals.drawCalls() + singleDraws;
            world.getDebugStats().set("Draw calls", std::format("{} for {} sprites and shapes", calls, pieces));
        }
    };
}

#endif //METEORSHIP_SPRITERENDERSYSTEM_H
