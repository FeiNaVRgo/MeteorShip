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
#include "Components/Hitbox.h"
#include "Components/Player.h"
#include "Components/ShaderEffects.h"
#include "Components/Transform.h"
#include "ECS/System.h"
#include "ECS/World.h"
#include "Graphics/DebugDraw.h"
#include "Graphics/RenderPipeline.h"

namespace ms::systems {
    // Draws every Drawable, health bars over damaged enemies, and with F1 the bounding
    // boxes, collision outlines, hitboxes and quadtree.
    class DrawingSystem : public ecs::System {
        // the sprite's tint this frame: red after a hit, see-through while the player blinks
        static sf::Color tint(ecs::ECS& ecs, const ecs::Entity entity, const components::Drawable& drawable,
                              const sf::Color normal) {
            sf::Color color = normal;
            if (drawable.flashFor > 0.f) color = sf::Color(255, 90, 90, normal.a);
            // the player's ship blinks while it can't be damaged
            if (const auto* health = ecs.tryGetComponent<components::Health>(entity);
                health && !health->dead && health->invulnerableFor > 0.f &&
                ecs.hasComponent<components::Player>(entity) &&
                static_cast<int>(health->invulnerableFor * 10.f) % 2 == 1) {
                color.a = static_cast<std::uint8_t>(normal.a * 0.35f);
            }
            return color;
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
            constexpr float HitFlashGlow = 1.f;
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
                            effect->apply(time);
                            states.shader = effect->shader;
                            glowStates.shader = effect->shader;
                        }
                    }
                    const float glow = std::clamp(drawable.glow, 0.f, RenderPipeline::GlowHeadroom);
                    if (drawable.vertices) {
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
                    // a hit makes the sprite flash brightly, even if it doesn't glow otherwise
                    const float brightness = drawable.flashFor > 0.f ? std::max(glow, HitFlashGlow) : glow;
                    if (brightness > 0.f) {
                        sprite.setColor(dimmed(color, brightness / RenderPipeline::GlowHeadroom));
                        emissive.draw(sprite, glowStates);
                    }
                    sprite.setColor(normal);
                });
        }

        // small bars above every damaged enemy, drawn in one batch
        static void drawEnemyHealthBars(sf::RenderTarget& target, ecs::ECS& ecs) {
            constexpr float width = 26.f;
            constexpr float height = 3.f;
            constexpr float above = 22.f; // px above the enemy's centre
            sf::VertexArray bars(sf::PrimitiveType::Triangles);
            ecs.view<components::Enemy, components::Health, components::Transform>().each(
                [&bars](ecs::Entity, const components::Enemy&, const components::Health& health,
                        const components::Transform& transform) {
                    if (health.dead || health.max <= 0.f || health.current >= health.max) return;
                    const float fraction = std::clamp(health.current / health.max, 0.f, 1.f);
                    const sf::Vector2f topLeft = transform.getPosition() - sf::Vector2f(width / 2.f, above);
                    graphics::appendRect(bars, {topLeft - sf::Vector2f(1.f, 1.f), {width + 2.f, height + 2.f}},
                                         sf::Color(0, 0, 0, 160));
                    graphics::appendRect(bars, {topLeft, {width * fraction, height}},
                                         fraction > 0.5f ? sf::Color(90, 210, 90) : sf::Color(230, 90, 60));
                });
            if (bars.getVertexCount() > 0) target.draw(bars);
        }

        static void drawDebug(sf::RenderTarget& target, World& world) {
            auto& ecs = world.getECS();
            world.getQuadtree().forEachNode([&target](const sf::FloatRect& bounds, auto) {
                graphics::drawRectOutline(target, bounds, sf::Color::Red);
            });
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
            drawEnemyHealthBars(scene, world.getECS());
            if (world.debugDraw) drawDebug(scene, world);
        }
    };
}

#endif //METEORSHIP_DRAWINGSYSTEM_H
