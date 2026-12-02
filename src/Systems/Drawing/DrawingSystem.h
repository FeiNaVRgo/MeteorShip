#ifndef METEORSHIP_DRAWINGSYSTEM_H
#define METEORSHIP_DRAWINGSYSTEM_H

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Drawable.h"
#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/HealthBar.h"
#include "Components/Hitbox.h"
#include "Components/Player.h"
#include "Components/ShaderEffects.h"
#include "Components/Rigidbody.h"
#include "Components/Projectile.h"
#include "Components/Transform.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Graphics/DebugDraw.h"
#include "Graphics/RenderPipeline.h"
#include "Systems/Queries.h"

namespace ms::systems {
    // Draws every Drawable, health bars over damaged enemies, and with F1 the bounding
    // boxes, collision outlines, hitboxes and quadtree.
    class DrawingSystem : public ecs::System {
        // The sprite's colour this frame, from its "tint" and "blink" effects
        // (actions.json: the hit flash, and the ship blinking while it can't be hurt).
        static sf::Color tint(ecs::ECS& ecs, const ecs::Entity entity, const components::Drawable& drawable,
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
        static bool blinkDim(ecs::ECS& ecs, const ecs::Entity entity, const components::Drawable& drawable) {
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
        static void applyEntityUniforms(ecs::ECS& ecs, const ecs::Entity entity, const graphics::ShaderEffect& effect) {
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
                const auto* body = ecs.tryGetComponent<components::Rigidbody>(entity);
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

        // Writes the sprite's normal map, turned with the entity, into the normal buffer.
        static void drawNormals(graphics::RenderPipeline& pipeline, const components::Transform& transform,
                                graphics::AnimatedSprite& animated, const sf::RenderStates& placed) {
            auto* encoder = pipeline.normalEncoder();
            auto& sprite = animated.sprite;
            const sf::Texture& albedo = sprite.getTexture();
            const float angle = transform.getRotation().asRadians();
            const sf::Vector2f scale = transform.getScale();
            encoder->setUniform("source", sf::Shader::CurrentTexture);
            encoder->setUniform("albedo", albedo);
            encoder->setUniform("rotation", sf::Vector2f(std::cos(angle), std::sin(angle)));
            encoder->setUniform("flip", sf::Vector2f(scale.x < 0.f ? -1.f : 1.f, scale.y < 0.f ? -1.f : 1.f));
            encoder->setUniform("depth", animated.normalDepth * std::clamp(pipeline.settings.normalStrength, 0.f, 2.f));
            sf::RenderStates states;
            states.transform = placed.transform;
            states.shader = encoder;
            sprite.setTexture(*animated.normalMap, false);
            pipeline.normals().draw(sprite, states);
            sprite.setTexture(albedo, false);
        }

        // Every Drawable into the scene. Glowing ones (Drawable::glow) and hit flashes
        // are drawn a second time into the emissive buffer, which is what blooms. An
        // entity with ShaderEffects is drawn (both times) through its current shader.
        // Sprites that don't glow write their normals for lighting.
        static void drawEntities(graphics::RenderPipeline& pipeline, ecs::ECS& ecs) {
            using graphics::RenderPipeline;
            auto& scene = pipeline.scene();
            auto& emissive = pipeline.emissive();
            const float time = pipeline.time();
            const bool normals = pipeline.usingNormals();
            sf::RenderStates glowStates;
            glowStates.blendMode = sf::BlendAdd; // overlapping bullets add up
            ecs.view<components::Transform, components::Drawable>().each(
                [&](const ecs::Entity entity, const components::Transform& transform, components::Drawable& drawable) {
                    sf::RenderStates states;
                    states.transform *= transform.getTransform();
                    glowStates.transform = states.transform;
                    glowStates.shader = nullptr;
                    if (const auto* effects = ecs.tryGetComponent<components::ShaderEffects>(entity)) {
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
                    scene.draw(sprite, states);
                    // light sources (anything that glows) aren't shaded
                    if (normals && glow <= 0.f && drawable.sprite->normalMap) {
                        drawNormals(pipeline, transform, *drawable.sprite, states);
                    }
                    // a tint (the hit flash) makes it glow too, even if it doesn't otherwise
                    const float brightness = drawable.tintFor > 0.f
                        ? std::clamp(std::max(glow, drawable.tintGlow), 0.f, RenderPipeline::GlowHeadroom)
                        : glow;
                    if (brightness > 0.f) {
                        sprite.setColor(dimmed(color, brightness / RenderPipeline::GlowHeadroom));
                        emissive.draw(sprite, glowStates);
                    }
                    sprite.setColor(normal);
                });
        }

        // small bars above every damaged enemy, drawn in one batch
        // Health bars over damaged entities, drawn in one batch: every enemy (with its
        // HealthBar's look, or the default one), and anything else with a HealthBar.
        static void drawHealthBars(sf::RenderTarget& target, ecs::ECS& ecs) {
            static const components::HealthBar defaultBar;
            sf::VertexArray bars(sf::PrimitiveType::Triangles);
            ecs.view<components::Health, components::Transform>().each(
                [&](const ecs::Entity entity, const components::Health& health, const components::Transform& transform) {
                    const auto* own = ecs.tryGetComponent<components::HealthBar>(entity);
                    if (!own && !ecs.hasComponent<components::Enemy>(entity)) return;
                    const auto& bar = own ? *own : defaultBar;
                    if (!bar.visible || health.dead || health.max <= 0.f) return;
                    if (!bar.always && health.current >= health.max) return;
                    const float fraction = std::clamp(health.current / health.max, 0.f, 1.f);
                    const sf::Vector2f topLeft = transform.getPosition() - sf::Vector2f(bar.width / 2.f, bar.above);
                    graphics::appendRect(bars, {topLeft - sf::Vector2f(1.f, 1.f), {bar.width + 2.f, bar.height + 2.f}},
                                         bar.background);
                    graphics::appendRect(bars, {topLeft, {bar.width * fraction, bar.height}},
                                         fraction > bar.lowBelow ? bar.color : bar.lowColor);
                });
            if (bars.getVertexCount() > 0) target.draw(bars);
        }

        // The chunk grid: the active chunks framed in cyan, and one ring of the inactive
        // chunks around them in grey (nothing there is indexed). Their coordinates and
        // entity counts are labelled by the HUD.
        static void drawChunks(sf::RenderTarget& target, const SpatialIndex& index) {
            const auto& grid = index.grid();
            index.activeRange().grown(1).forEach([&](const ChunkCoord chunk) {
                if (!index.isActive(chunk)) graphics::drawRectOutline(target, grid.boundsOf(chunk), sf::Color(110, 110, 120));
            });
            sf::VertexArray frames(sf::PrimitiveType::Triangles);
            index.forEachChunk([&](const ChunkCoord chunk, const Quadtree&) {
                graphics::appendRectBorder(frames, grid.boundsOf(chunk), 2.f, sf::Color(70, 210, 255));
            });
            if (frames.getVertexCount() > 0) target.draw(frames);
        }

        static void drawDebug(sf::RenderTarget& target, World& world) {
            auto& ecs = world.getECS();
            world.getSpatialIndex().forEachNode([&target](const sf::FloatRect& bounds, auto) {
                graphics::drawRectOutline(target, bounds, sf::Color::Red);
            });
            drawChunks(target, world.getSpatialIndex());
            ecs.view<components::BoundingBox>().each([&target](ecs::Entity, const components::BoundingBox& box) {
                graphics::drawRectOutline(target, box.bounds, sf::Color::Green);
            });
            ecs.view<components::CollisionShape, components::Transform>().each(
                [&target](ecs::Entity, const components::CollisionShape& shape, const components::Transform& transform) {
                    graphics::drawOutline(target, shape.getVertices(), sf::Color::Yellow,
                                          sf::RenderStates(transform.getTransform()));
                });
            ecs.view<components::Hitbox, components::Transform>().each(
                [&target](ecs::Entity, const components::Hitbox& hitbox, const components::Transform& transform) {
                    for (const auto& box : hitbox.rectangles) {
                        graphics::drawOutline(target, box.corners(), sf::Color::Magenta,
                                              sf::RenderStates(transform.getTransform()));
                    }
                });
        }

    public:
        void render() override {
            auto& world = getWorld();
            auto& pipeline = world.getRenderPipeline();
            auto& scene = pipeline.scene();
            drawEntities(pipeline, world.getECS());
            drawHealthBars(scene, world.getECS());
            if (world.debugDraw) drawDebug(scene, world);
        }
    };
}

#endif //METEORSHIP_DRAWINGSYSTEM_H
