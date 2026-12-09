#ifndef METEORSHIP_DRAWINGSYSTEM_H
#define METEORSHIP_DRAWINGSYSTEM_H

#include <algorithm>
#include <cmath>
#include <cstdint>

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
    class DrawingSystem : public engine::ecs::System {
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
        // shader uses it (SHADERS.md, "Entity state"). Set before the effect's own
        // uniforms, so a value given in JSON or Lua wins.
        //   health        0..1: current / max health (1 without Health)
        //   life          0..1: a projectile's life left (1 for anything else)
        //   speed         px/s
        //   velocity      px/s, as vec2
        //   invulnerable  1 while it can't be hurt, else 0
        static void applyEntityUniforms(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::graphics::ShaderEffect& effect) {
            if (!effect.uses) return;
            const auto* health = ecs.tryGetComponent<components::Health>(entity);
            if (effect.usesUniform("health")) {
                effect.shader->setUniform("health", health && health->max > 0.f
                                                         ? std::clamp(health->current / health->max, 0.f, 1.f)
                                                         : 1.f);
            }
            if (effect.usesUniform("invulnerable")) {
                effect.shader->setUniform("invulnerable", health && health->invulnerableFor > 0.f ? 1.f : 0.f);
            }
            if (effect.usesUniform("life")) {
                const auto* projectile = ecs.tryGetComponent<components::Projectile>(entity);
                const float total = projectile ? projectile->lifeTime + projectile->age : 0.f;
                effect.shader->setUniform("life", total > 0.f ? std::clamp(projectile->lifeTime / total, 0.f, 1.f)
                                                              : 1.f);
            }
            if (effect.usesUniform("speed") || effect.usesUniform("velocity")) {
                const auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(entity);
                const sf::Vector2f velocity = body ? body->velocity : sf::Vector2f{};
                if (effect.usesUniform("speed")) effect.shader->setUniform("speed", velocity.length());
                if (effect.usesUniform("velocity")) effect.shader->setUniform("velocity", velocity);
            }
        }

        // `color` with its RGB scaled by `brightness` (0..1)
        static sf::Color dimmed(const sf::Color color, const float brightness) {
            const auto scale = [brightness](const std::uint8_t channel) {
                return static_cast<std::uint8_t>(std::clamp(channel * brightness, 0.f, 255.f));
            };
            return {scale(color.r), scale(color.g), scale(color.b), color.a};
        }

        // `sprite` read from `fine`, its RotSprite copy: the quad sf::Sprite draws, with
        // texture coordinates FineScale times bigger
        static void drawFine(sf::RenderTarget& target, const sf::Sprite& sprite, const sf::Texture& fine,
                             sf::RenderStates states) {
            constexpr float scale = static_cast<float>(engine::utility::AssetManager::FineScale);
            const sf::FloatRect rect(sprite.getTextureRect());
            const sf::Vector2f size{std::abs(rect.size.x), std::abs(rect.size.y)};
            const float left = rect.position.x * scale;
            const float top = rect.position.y * scale;
            const float right = (rect.position.x + rect.size.x) * scale;
            const float bottom = (rect.position.y + rect.size.y) * scale;
            const sf::Color color = sprite.getColor();
            const sf::Vertex quad[4] = {{{0.f, 0.f}, color, {left, top}},
                                        {{0.f, size.y}, color, {left, bottom}},
                                        {{size.x, 0.f}, color, {right, top}},
                                        {size, color, {right, bottom}}};
            states.transform *= sprite.getTransform();
            states.texture = &fine;
            target.draw(quad, 4, sf::PrimitiveType::TriangleStrip, states);
        }

        // the sprite, from its RotSprite copy when it has one
        static void drawSprite(sf::RenderTarget& target, const sf::Sprite& sprite, const sf::Texture* fine,
                               const sf::RenderStates& states) {
            if (fine) {
                drawFine(target, sprite, *fine, states);
            } else {
                target.draw(sprite, states);
            }
        }

        // Writes the sprite's normal map, turned with the entity, into the normal buffer.
        // With RotSprite copies of both the sprite and its normal map, from those.
        static void drawNormals(engine::graphics::RenderPipeline& pipeline, const engine::utility::AssetManager& assets,
                                const engine::components::Transform& transform,
                                engine::graphics::AnimatedSprite& animated, const sf::RenderStates& placed) {
            auto* encoder = pipeline.normalEncoder();
            auto& sprite = animated.sprite;
            const sf::Texture& albedo = sprite.getTexture();
            const sf::Texture* fineAlbedo = assets.fineTexture(albedo);
            const sf::Texture* fineNormals = fineAlbedo ? assets.fineTexture(*animated.normalMap) : nullptr;
            const float angle = transform.getRotation().asRadians();
            const sf::Vector2f scale = transform.getScale();
            encoder->setUniform("source", sf::Shader::CurrentTexture);
            encoder->setUniform("albedo", fineNormals ? *fineAlbedo : albedo);
            encoder->setUniform("rotation", sf::Vector2f(std::cos(angle), std::sin(angle)));
            encoder->setUniform("flip", sf::Vector2f(scale.x < 0.f ? -1.f : 1.f, scale.y < 0.f ? -1.f : 1.f));
            encoder->setUniform("depth", animated.normalDepth * std::clamp(pipeline.settings.normalStrength, 0.f, 2.f));
            sf::RenderStates states;
            states.transform = placed.transform;
            states.shader = encoder;
            if (fineNormals) {
                drawFine(pipeline.normals(), sprite, *fineNormals, states);
                return;
            }
            sprite.setTexture(*animated.normalMap, false);
            pipeline.normals().draw(sprite, states);
            sprite.setTexture(albedo, false);
        }

        // Every Drawable on that layer (Drawable::background or not) into the scene.
        // Glowing ones (Drawable::glow) and hit flashes are drawn a second time into the
        // emissive buffer, which is what blooms. An entity with ShaderEffects is drawn
        // (both times) through its current shader. Sprites that don't glow write their
        // normals for lighting.
        static void drawEntities(engine::graphics::RenderPipeline& pipeline, const engine::utility::AssetManager& assets,
                                 engine::ecs::ECS& ecs, const bool background) {
            using engine::graphics::RenderPipeline;
            auto& scene = pipeline.objects();
            auto& emissive = pipeline.emissive();
            const float time = pipeline.time();
            const bool normals = pipeline.usingNormals();
            sf::RenderStates glowStates;
            glowStates.blendMode = sf::BlendAdd; // overlapping bullets add up
            ecs.view<engine::components::Transform, engine::components::Drawable>(engine::ecs::exclude<engine::components::Dormant>).each(
                [&](const engine::ecs::Entity entity, const engine::components::Transform& transform, engine::components::Drawable& drawable) {
                    if (drawable.background != background) return;
                    sf::RenderStates states;
                    states.transform *= transform.getTransform();
                    glowStates.transform = states.transform;
                    glowStates.shader = nullptr;
                    if (const auto* effects = ecs.tryGetComponent<engine::components::ShaderEffects>(entity)) {
                        if (const auto* effect = effects->current(); effect && effect->shader) {
                            applyEntityUniforms(ecs, entity, *effect);
                            effect->apply(time);
                            states.shader = effect->shader;
                            glowStates.shader = effect->shader;
                        }
                    }
                    const float glow = std::clamp(drawable.glow, 0.f, RenderPipeline::GlowHeadroom);
                    if (drawable.vertices) {
                        // a blinking shape (scrap about to vanish) is drawn see-through, without glow
                        if (blinkDim(ecs, entity, drawable)) {
                            sf::VertexArray faded = *drawable.vertices;
                            for (std::size_t i = 0; i < faded.getVertexCount(); ++i) {
                                faded[i].color.a = static_cast<std::uint8_t>(faded[i].color.a * drawable.blinkAlpha);
                            }
                            scene.draw(faded, states);
                        } else {
                            scene.draw(*drawable.vertices, states);
                            if (glow > 0.f) {
                                // shapes have no tint to scale, so dim a copy of their colours
                                sf::VertexArray copy = *drawable.vertices;
                                for (std::size_t i = 0; i < copy.getVertexCount(); ++i) {
                                    copy[i].color = dimmed(copy[i].color, glow / RenderPipeline::GlowHeadroom);
                                }
                                emissive.draw(copy, glowStates);
                            }
                        }
                    }
                    if (!drawable.sprite) return;
                    auto& sprite = drawable.sprite->sprite;
                    const sf::Color normal = sprite.getColor();
                    const sf::Color color = tint(ecs, entity, drawable, normal);
                    if (color != normal) sprite.setColor(color);
                    const sf::Texture* fine = assets.fineTexture(sprite.getTexture());
                    drawSprite(scene, sprite, fine, states);
                    // light sources (anything that glows) aren't shaded
                    if (normals && glow <= 0.f && drawable.sprite->normalMap) {
                        drawNormals(pipeline, assets, transform, *drawable.sprite, states);
                    }
                    // a tint (the hit flash) makes it glow too, even if it doesn't otherwise
                    const float brightness = drawable.tintFor > 0.f
                        ? std::clamp(std::max(glow, drawable.tintGlow), 0.f, RenderPipeline::GlowHeadroom)
                        : glow;
                    if (brightness > 0.f) {
                        sprite.setColor(dimmed(color, brightness / RenderPipeline::GlowHeadroom));
                        drawSprite(emissive, sprite, fine, glowStates);
                    }
                    sprite.setColor(normal);
                });
        }

        // small bars above every damaged enemy, drawn in one batch
        // Health bars over damaged entities, drawn in one batch: every enemy (with its
        // HealthBar's look, or the default one), and anything else with a HealthBar.
        static void drawHealthBars(sf::RenderTarget& target, engine::ecs::ECS& ecs) {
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
            if (bars.getVertexCount() > 0) target.draw(bars);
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
            auto& objects = pipeline.objects();
            // gravity lenses bend the starfield behind them (in space, before anything
            // lies on it), then big bodies go under everything else
            drawGravityLenses(world);
            drawEntities(pipeline, assets, world.getECS(), true);
            drawEntities(pipeline, assets, world.getECS(), false);
            drawHealthBars(objects, world.getECS());
            if (world.debugDraw) drawDebug(objects, world);
        }
    };
}

#endif //METEORSHIP_DRAWINGSYSTEM_H
