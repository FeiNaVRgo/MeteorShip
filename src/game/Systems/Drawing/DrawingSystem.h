#ifndef METEORSHIP_DRAWINGSYSTEM_H
#define METEORSHIP_DRAWINGSYSTEM_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <numbers>
#include <type_traits>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/BoundingBox.h"
#include "engine/Components/CollisionShape.h"
#include "engine/Components/Drawable.h"
#include "game/Components/Enemy.h"
#include "game/Components/Health.h"
#include "game/Components/HealthBar.h"
#include "engine/Components/Hitbox.h"
#include "game/Components/Player.h"
#include "engine/Components/ShaderEffects.h"
#include "engine/Components/Rigidbody.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/System.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/DebugDraw.h"
#include "engine/Graphics/RenderPipeline.h"
#include "engine/Graphics/SpriteBatch.h"
#include "engine/Utility/AssetManager.h"
#include "game/Game.h"
#include "game/Systems/Drawing/GravityLensDrawing.h"
#include "game/Systems/Queries.h"

namespace ms::systems {
    // Draws the gravity lenses (GravityLensDrawing.h) into space, then onto the pixel
    // grid (RenderPipeline.h) every Drawable (the background ones first), health bars
    // over damaged enemies, and with F1 the bounding boxes, collision outlines,
    // hitboxes and quadtree. Sprites are drawn from their RotSprite copy when they
    // have one (AssetManager::fineTexture), so they turn cleanly on the grid.
    //
    // The grid's targets are filled in batches (SpriteBatch.h): every sprite and shape
    // goes into the objects, normals or emissive batch, and each batch goes out in a few
    // draw calls at the end, each target once. One drawn through its own shader (a
    // material, a hit flash) is a piece of the batch too, drawn alone with its uniforms
    // set right before it. F1 shows how many draw calls ("Draw calls").
    class DrawingSystem : public engine::ecs::System {
        using SpriteBatch = engine::graphics::SpriteBatch<>;
        using SpriteKey = engine::graphics::SpriteKey;
        static constexpr float FineScale = static_cast<float>(engine::utility::AssetManager::FineScale);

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
        SpriteBatch objects;
        SpriteBatch emissive;
        engine::graphics::SpriteBatch<NormalKey> normals;
        // entities drawn through their own shader this frame; a batch piece's SpriteKey::piece
        // is its index here
        std::vector<engine::ecs::Entity> shaded;
        std::size_t pieces = 0;      // sprites and shapes drawn this frame
        std::size_t singleDraws = 0; // draw calls this frame outside the batches (lines, points)

        // The sprite's colour this frame, from its "tint" and "blink" effects
        // (actions.json: the hit flash, and the ship blinking while it can't be hurt).
        static sf::Color tint(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::components::Drawable& drawable,
                              const sf::Color normal) {
            sf::Color color = normal;
            if (drawable.tintFor > 0.f) {
                color = drawable.tintColor;
                color.a = normal.a;
            }
            if (blinkDim(ecs, entity, drawable)) color.a = static_cast<std::uint8_t>(normal.a * drawable.blinkAlpha);
            return color;
        }

        // true while a "blink" effect has it in its dimmed half (a wreck doesn't blink)
        static bool blinkDim(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::components::Drawable& drawable) {
            return drawable.blinkFor > 0.f && !isDead(ecs, entity) &&
                   static_cast<int>(drawable.blinkFor * drawable.blinkRate) % 2 == 1;
        }

        // An entity's state for the shader it is drawn with, each value only when the
        // shader uses it (SHADERS.md, "Entity state"). Set after ShaderEffect::apply; a
        // value the effect gives itself (JSON or Lua) wins.
        //   health        0..1: current / max health (1 without Health)
        //   life          0..1: a projectile's life left (1 for anything else)
        //   speed         px/s
        //   velocity      px/s, as vec2
        //   invulnerable  1 while it can't be hurt, else 0
        static void applyEntityUniforms(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::graphics::ShaderEffect& effect) {
            if (!effect.uses) return;
            const auto* health = ecs.tryGetComponent<components::Health>(entity);
            if (effect.usesUniform("health")) {
                effect.setIfUsed("health", health && health->max > 0.f ? std::clamp(health->current / health->max, 0.f, 1.f)
                                                                       : 1.f);
            }
            if (effect.usesUniform("invulnerable")) {
                effect.setIfUsed("invulnerable", health && health->invulnerableFor > 0.f ? 1.f : 0.f);
            }
            if (effect.usesUniform("life")) {
                const auto* projectile = ecs.tryGetComponent<components::Projectile>(entity);
                const float total = projectile ? projectile->lifeTime + projectile->age : 0.f;
                effect.setIfUsed("life", total > 0.f ? std::clamp(projectile->lifeTime / total, 0.f, 1.f) : 1.f);
            }
            if (effect.usesUniform("speed") || effect.usesUniform("velocity")) {
                const auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(entity);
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
        static sf::Color normalColor(const engine::components::Transform& transform, const std::uint8_t alpha) {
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
        static void prepareShader(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const float time) {
            const auto* effects = ecs.tryGetComponent<engine::components::ShaderEffects>(entity);
            const auto* effect = effects ? effects->current() : nullptr;
            if (!effect || !effect->shader) return;
            effect->apply(time);
            applyEntityUniforms(ecs, entity, *effect);
        }

        // what a batch's run is drawn with; a shaded piece gets its entity's uniforms first
        [[nodiscard]] auto statesFor(engine::ecs::ECS& ecs, const float time) const {
            return [this, &ecs, time](const SpriteKey& key) {
                if (key.shader && key.piece < shaded.size()) prepareShader(ecs, shaded[key.piece], time);
                return key.states();
            };
        }

        // A sprite into `batch`, from `fine` (its RotSprite copy) when it has one, through
        // `shader` (nullptr: none) as shaded piece number `piece`.
        static void putSprite(SpriteBatch& batch, const sf::Shader* shader, const std::uint32_t piece,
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
        void putShape(engine::ecs::ECS& ecs, const float time, SpriteBatch& batch, Target&& target,
                      const sf::Shader* shader, const std::uint32_t piece, const sf::VertexArray& shape,
                      const sf::Transform& placed, const sf::BlendMode blendMode, Recolor recolor = nullptr) {
            constexpr bool keepColors = std::is_null_pointer_v<Recolor>;
            const SpriteKey key{nullptr, blendMode, shader, shader ? piece : 0};
            if (SpriteBatch::joins(shape.getPrimitiveType())) {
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
        void addNormals(const engine::utility::AssetManager& assets, const float strength,
                        const engine::components::Transform& transform, const engine::graphics::AnimatedSprite& animated,
                        const sf::Transform& placed, const std::uint8_t alpha) {
            const sf::Texture& albedo = animated.sprite.getTexture();
            const sf::Texture* fineAlbedo = assets.fineTexture(albedo);
            const sf::Texture* fineNormals = fineAlbedo ? assets.fineTexture(*animated.normalMap) : nullptr;
            const NormalKey key{fineNormals ? fineNormals : animated.normalMap, fineNormals ? fineAlbedo : &albedo,
                                animated.normalDepth * strength};
            normals.addSprite(key, animated.sprite, placed, normalColor(transform, alpha), fineNormals ? FineScale : 1.f);
        }

        // the normals batch into the normal buffer, each run through the encoder with its
        // own textures and depth
        void drawNormals(engine::graphics::RenderPipeline& pipeline) {
            sf::Shader* encoder = pipeline.normalEncoder();
            engine::graphics::UniformTable* uniforms = pipeline.normalEncoderUniforms();
            engine::graphics::setUniform(*encoder, uniforms, "source", sf::Shader::CurrentTexture);
            normals.draw(pipeline.normals(), [encoder, uniforms](const NormalKey& key) {
                engine::graphics::setUniform(*encoder, uniforms, "albedo", *key.albedo);
                engine::graphics::setUniform(*encoder, uniforms, "depth", key.depth);
                sf::RenderStates states;
                states.texture = key.normals;
                states.shader = encoder;
                return states;
            });
        }

        // Every Drawable on that layer (Drawable::background or not) into the objects
        // batch. Glowing ones (Drawable::glow) and hit flashes go a second time into the
        // emissive batch, which is what blooms. An entity with ShaderEffects is drawn
        // (both times) through its current shader. Sprites that don't glow add their
        // normals for lighting.
        void drawEntities(engine::graphics::RenderPipeline& pipeline, const engine::utility::AssetManager& assets,
                          engine::ecs::ECS& ecs, const bool background) {
            using engine::graphics::RenderPipeline;
            // asked for only when a line or point shape needs drawing at once: emissive()
            // marks the frame as glowing (RenderPipeline skips the bloom otherwise)
            const auto objectTarget = [&pipeline]() -> sf::RenderTarget& { return pipeline.objects(); };
            const auto emissiveTarget = [&pipeline]() -> sf::RenderTarget& { return pipeline.emissive(); };
            const float time = pipeline.time();
            const bool lit = pipeline.usingNormals();
            const float strength = std::clamp(pipeline.settings.normalStrength, 0.f, 2.f);
            ecs.view<engine::components::Transform, engine::components::Drawable>(engine::ecs::exclude<engine::components::Dormant>).each(
                [&](const engine::ecs::Entity entity, const engine::components::Transform& transform, const engine::components::Drawable& drawable) {
                    if (drawable.background != background) return;
                    const sf::Transform& placed = transform.getTransform();
                    const sf::Shader* shader = nullptr;
                    const auto piece = static_cast<std::uint32_t>(shaded.size());
                    if (const auto* effects = ecs.tryGetComponent<engine::components::ShaderEffects>(entity)) {
                        if (const auto* effect = effects->current(); effect && effect->shader) {
                            // its uniforms are set when its pieces are drawn (statesFor)
                            shaded.push_back(entity);
                            shader = effect->shader;
                        }
                    }
                    const float glow = std::clamp(drawable.glow, 0.f, RenderPipeline::GlowHeadroom);
                    if (drawable.vertices) {
                        ++pieces;
                        // a blinking shape (scrap about to vanish) is drawn see-through, without glow
                        if (blinkDim(ecs, entity, drawable)) {
                            const float alpha = drawable.blinkAlpha;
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
                    const sf::Color color = tint(ecs, entity, drawable, sprite.getColor());
                    const sf::Texture* fine = assets.fineTexture(sprite.getTexture());
                    putSprite(objects, shader, piece, sprite, fine, placed, color, sf::BlendAlpha);
                    // light sources (anything that glows) aren't shaded
                    if (lit && glow <= 0.f && drawable.sprite->normalMap) {
                        addNormals(assets, strength, transform, *drawable.sprite, placed, color.a);
                    }
                    // a tint (the hit flash) makes it glow too, even if it doesn't otherwise
                    const float brightness = drawable.tintFor > 0.f
                        ? std::clamp(std::max(glow, drawable.tintGlow), 0.f, RenderPipeline::GlowHeadroom)
                        : glow;
                    if (brightness > 0.f) {
                        // overlapping bullets add up
                        putSprite(emissive, shader, piece, sprite, fine, placed,
                                  dimmed(color, brightness / RenderPipeline::GlowHeadroom), sf::BlendAdd);
                    }
                });
        }

        // Health bars over damaged entities, into the objects batch: every enemy (with
        // its HealthBar's look, or the default one), and anything else with a HealthBar.
        void addHealthBars(engine::ecs::ECS& ecs) {
            static const components::HealthBar defaultBar;
            sf::VertexArray bars(sf::PrimitiveType::Triangles);
            ecs.view<components::Health, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>).each(
                [&](const engine::ecs::Entity entity, const components::Health& health, const engine::components::Transform& transform) {
                    const auto* own = ecs.tryGetComponent<components::HealthBar>(entity);
                    if (!own && !ecs.hasComponent<components::Enemy>(entity)) return;
                    const auto& bar = own ? *own : defaultBar;
                    if (!bar.visible || health.dead || health.max <= 0.f) return;
                    if (!bar.always && health.current >= health.max) return;
                    const float fraction = std::clamp(health.current / health.max, 0.f, 1.f);
                    const sf::Vector2f topLeft = transform.getPosition() - sf::Vector2f(bar.width / 2.f, bar.above);
                    engine::graphics::appendRect(bars, {topLeft - sf::Vector2f(1.f, 1.f), {bar.width + 2.f, bar.height + 2.f}},
                                         bar.background);
                    engine::graphics::appendRect(bars, {topLeft, {bar.width * fraction, bar.height}},
                                         fraction > bar.lowBelow ? bar.color : bar.lowColor);
                });
            objects.addShape({}, bars, sf::Transform::Identity);
        }

        // The active chunks framed in cyan (everything on screen is in one). The HUD tags
        // them and shows the rest of the chunks on its chunk map.
        static void drawChunks(sf::RenderTarget& target, const engine::systems::SpatialIndex& index) {
            const auto& grid = index.grid();
            sf::VertexArray frames(sf::PrimitiveType::Triangles);
            index.forEachChunk([&](const engine::systems::ChunkCoord chunk, const engine::systems::Quadtree&) {
                engine::graphics::appendRectBorder(frames, grid.boundsOf(chunk), 2.f, sf::Color(70, 210, 255));
            });
            if (frames.getVertexCount() > 0) target.draw(frames);
        }

        static void drawDebug(sf::RenderTarget& target, engine::World& world) {
            auto& ecs = world.getECS();
            world.getSpatialIndex().forEachNode([&target](const sf::FloatRect& bounds, auto) {
                engine::graphics::drawRectOutline(target, bounds, sf::Color::Red);
            });
            drawChunks(target, world.getSpatialIndex());
            ecs.view<engine::components::BoundingBox>().each([&target](engine::ecs::Entity, const engine::components::BoundingBox& box) {
                engine::graphics::drawRectOutline(target, box.bounds, sf::Color::Green);
            });
            ecs.view<engine::components::CollisionShape, engine::components::Transform>().each(
                [&target](engine::ecs::Entity, const engine::components::CollisionShape& shape, const engine::components::Transform& transform) {
                    engine::graphics::drawOutline(target, shape.getVertices(), sf::Color::Yellow,
                                          sf::RenderStates(transform.getTransform()));
                });
            ecs.view<engine::components::Hitbox, engine::components::Transform>().each(
                [&target](engine::ecs::Entity, const engine::components::Hitbox& hitbox, const engine::components::Transform& transform) {
                    for (const auto& box : hitbox.rectangles) {
                        engine::graphics::drawOutline(target, box.corners(), sf::Color::Magenta,
                                              sf::RenderStates(transform.getTransform()));
                    }
                });
        }

    public:
        void render() override {
            auto& world = getWorld();
            auto& pipeline = world.getRenderPipeline();
            const auto& assets = world.getGame().getAssetManager();
            pieces = 0;
            singleDraws = 0;
            shaded.clear();
            objects.resetCalls();
            emissive.resetCalls();
            normals.resetCalls();
            // gravity lenses bend the starfield behind them (in space, before anything
            // lies on it), then big bodies go under everything else
            drawGravityLenses(world);
            drawEntities(pipeline, assets, world.getECS(), true);
            drawEntities(pipeline, assets, world.getECS(), false);
            addHealthBars(world.getECS());
            // each target once, with everything batched for it in the order it came; the
            // emissive one only when something glows, so the bloom can be skipped
            auto& ecs = world.getECS();
            objects.draw(pipeline.objects(), statesFor(ecs, pipeline.time()));
            if (world.debugDraw) drawDebug(pipeline.objects(), world);
            if (!normals.empty()) drawNormals(pipeline);
            if (!emissive.empty()) emissive.draw(pipeline.emissive(), statesFor(ecs, pipeline.time()));
            const std::size_t calls = objects.drawCalls() + emissive.drawCalls() + normals.drawCalls() + singleDraws;
            world.getDebugStats().set("Draw calls", std::format("{} for {} sprites and shapes", calls, pieces));
        }
    };
}

#endif //METEORSHIP_DRAWINGSYSTEM_H
