//
// Created by iformat on 6/24/26.
//

#ifndef METEORSHIP_DRAWINGSYSTEM_H
#define METEORSHIP_DRAWINGSYSTEM_H

#include <algorithm>
#include <cstdint>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/RectangleShape.hpp>
#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Drawable.h"
#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Hitbox.h"
#include "Components/Player.h"
#include "Components/Transform.h"
#include "ECS/ECS.h"
#include "ECS/World.h"

namespace ms::systems {
    class DrawingSystem : public ecs::System {
    public:
        static void drawBoundingBox(
            sf::RenderTarget& target,
            const components::BoundingBox& boundingBox) {
            sf::RectangleShape rectangle(boundingBox.bounds.size);
            rectangle.setPosition(boundingBox.bounds.position);
            rectangle.setFillColor(sf::Color::Transparent);
            rectangle.setOutlineColor(sf::Color::Green);
            rectangle.setOutlineThickness(1.f);
            target.draw(rectangle);
        }

        static void drawCollisionShape(
            sf::RenderTarget& target,
            const components::CollisionShape& collisionShape,
            const components::Transform& transform) {
            if (collisionShape.getVertices().size() < 3) {
                return;
            }

            sf::VertexArray outline(
                sf::PrimitiveType::LineStrip, collisionShape.getVertices().size() + 1);
            const auto& transformMatrix = transform.getTransform();
            for (std::size_t i = 0; i <= collisionShape.getVertices().size(); ++i) {
                outline[i].position = transformMatrix.transformPoint(
                    collisionShape.getVertices()[i % collisionShape.getVertices().size()]);
                outline[i].color = sf::Color::Yellow;
            }
            target.draw(outline);
        }

        static void drawHitboxes(
            sf::RenderTarget& target,
            const components::Hitbox& hitbox,
            const components::Transform& transform) {
            sf::RenderStates states = sf::RenderStates::Default;
            states.transform *= transform.getTransform();

            for (const auto& bounds : hitbox.rectangles) {
                const auto horizontal = bounds.axes[0] * bounds.extents.x;
                const auto vertical = bounds.axes[1] * bounds.extents.y;
                const sf::Vector2f corners[] = {
                    bounds.center - horizontal - vertical,
                    bounds.center + horizontal - vertical,
                    bounds.center + horizontal + vertical,
                    bounds.center - horizontal + vertical,
                    bounds.center - horizontal - vertical
                };
                sf::VertexArray outline(sf::PrimitiveType::LineStrip, 5);
                for (std::size_t i = 0; i < 5; ++i) {
                    outline[i].position = corners[i];
                    outline[i].color = sf::Color::Magenta;
                }
                target.draw(outline, states);
            }
        }

        // Small bars above every damaged enemy, drawn in one batch.
        static void drawEnemyHealthBars(sf::RenderTarget& target, ecs::ECS& ecs) {
            constexpr float width = 26.f;
            constexpr float height = 3.f;
            constexpr float above = 22.f; // px above the enemy's centre
            sf::VertexArray bars(sf::PrimitiveType::Triangles);
            const auto addRect = [&bars](const sf::Vector2f topLeft, const sf::Vector2f size,
                                         const sf::Color color) {
                const sf::Vector2f tr = topLeft + sf::Vector2f(size.x, 0.f);
                const sf::Vector2f br = topLeft + size;
                const sf::Vector2f bl = topLeft + sf::Vector2f(0.f, size.y);
                for (const auto& corner : {topLeft, tr, br, topLeft, br, bl}) {
                    bars.append(sf::Vertex{corner, color});
                }
            };
            ecs.view<components::Enemy, components::Health, components::Transform>().each(
                [&addRect](ecs::Entity const&, const components::Enemy&, const components::Health& health,
                           const components::Transform& transform) {
                    if (health.dead || health.max <= 0.f || health.current >= health.max) return;
                    const float fraction = std::clamp(health.current / health.max, 0.f, 1.f);
                    const sf::Vector2f topLeft =
                        transform.getPosition() - sf::Vector2f(width / 2.f, above);
                    addRect(topLeft - sf::Vector2f(1.f, 1.f), {width + 2.f, height + 2.f}, sf::Color(0, 0, 0, 160));
                    addRect(topLeft, {width * fraction, height},
                            fraction > 0.5f ? sf::Color(90, 210, 90) : sf::Color(230, 90, 60));
                });
            if (bars.getVertexCount() > 0) target.draw(bars);
        }

        void render() override {
            auto& renderWindow = getWorld().getMainWindow();
            auto& ecs = getWorld().getECS();
            ecs.view<components::Transform, components::Drawable>().each(
                [&renderWindow, &ecs](ecs::Entity const& entity, components::Transform& transform, components::Drawable& drawable) {
                    sf::RenderStates states = sf::RenderStates::Default;
                    states.transform *= transform.getTransform();

                    if (drawable.vertices.has_value()) renderWindow.draw(drawable.vertices.value(), states);
                    if (drawable.sprite.has_value()) {
                        auto& sprite = drawable.sprite.value().sprite;
                        const sf::Color normal = sprite.getColor();
                        sf::Color color = normal;
                        // red tint right after a hit
                        if (drawable.flashFor > 0.f) color = sf::Color(255, 90, 90, normal.a);
                        // the player's ship blinks while it can't be damaged
                        if (const auto* health = ecs.tryGetComponent<components::Health>(entity);
                            health && !health->dead && health->invulnerableFor > 0.f &&
                            ecs.hasComponent<components::Player>(entity) &&
                            static_cast<int>(health->invulnerableFor * 10.f) % 2 == 1) {
                            color.a = static_cast<std::uint8_t>(normal.a * 0.35f);
                        }
                        if (color != normal) sprite.setColor(color);
                        renderWindow.draw(sprite, states);
                        if (color != normal) sprite.setColor(normal);
                    }
            });
            drawEnemyHealthBars(renderWindow, ecs);

            if (!getWorld().debugDraw) return;

            auto& entityManager = getWorld().getECS();
            entityManager.view<components::BoundingBox>().each(
                [&renderWindow](
                    ecs::Entity const&,
                    const components::BoundingBox& boundingBox) {
                    drawBoundingBox(renderWindow, boundingBox);
                });
            entityManager.view<components::CollisionShape, components::Transform>().each(
                [&renderWindow](
                    ecs::Entity const&,
                    const components::CollisionShape& collisionShape,
                    const components::Transform& transform) {
                    drawCollisionShape(renderWindow, collisionShape, transform);
                });
            entityManager.view<components::Hitbox, components::Transform>().each(
                [&renderWindow](
                    ecs::Entity const&,
                    const components::Hitbox& hitbox,
                    const components::Transform& transform) {
                    drawHitboxes(renderWindow, hitbox, transform);
                });
        }
    };
}
#endif //METEORSHIP_DRAWINGSYSTEM_H
