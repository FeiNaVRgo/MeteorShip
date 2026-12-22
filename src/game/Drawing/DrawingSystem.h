#ifndef METEORSHIP_DRAWINGSYSTEM_H
#define METEORSHIP_DRAWINGSYSTEM_H

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Graphics/DebugDraw.h"
#include "engine/Graphics/SpriteRenderSystem.h"
#include "engine/Physics/BoundingBox.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Combat/Health.h"
#include "game/Combat/HealthBar.h"
#include "game/Combat/Projectile.h"
#include "game/Combat/Queries.h"
#include "game/Combat/Slowed.h"
#include "game/Drawing/GravityLensDrawing.h"
#include "game/Drawing/Ice.h"
#include "game/Drawing/Tint.h"
#include "game/Enemies/Enemy.h"
#include "game/Saves/SettingsData.h"

namespace ms::drawing {
    // The engine's sprite drawing (engine/Graphics/SpriteRenderSystem.h) with what is
    // MeteorShip's: the gravity lenses bend the starfield before anything is drawn, tints
    // and blinks (Tint.h) and being slowed change how sprites look, shaders read health and a
    // shot's life, and ice goes over what is frozen, bubbles over what is shielded and health
    // bars over damaged enemies.
    class DrawingSystem : public engine::graphics::SpriteRenderSystem {
    protected:
        void beforeEntities(engine::World& world) override { drawGravityLenses(world); }

        // what is slowed is bluer the slower it is, and frozen it glows; a tint draws the sprite in
        // its colour and makes it glow; a blink dims it in its dim half (a wreck doesn't blink)
        void adjustLook(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::graphics::Drawable&,
                        EntityLook& look) const override {
            if (const auto* slowed = ecs.tryGetComponent<combat::Slowed>(entity)) {
                constexpr sf::Color Ice{120, 200, 255};
                const float blue = slowed->isFrozen() ? 1.f : 0.3f + 0.5f * slowed->amount;
                const auto towards = [blue](const std::uint8_t from, const std::uint8_t to) {
                    return static_cast<std::uint8_t>(static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * blue);
                };
                look.color = sf::Color(towards(look.color.r, Ice.r), towards(look.color.g, Ice.g),
                                       towards(look.color.b, Ice.b), look.color.a);
                if (slowed->isFrozen()) look.glow = std::max(look.glow, 0.5f);
            }
            if (const auto* tint = ecs.tryGetComponent<Tint>(entity)) {
                look.color = sf::Color(tint->color.r, tint->color.g, tint->color.b, look.color.a);
                look.glow = std::max(look.glow, tint->glow);
            }
            if (const auto* blink = ecs.tryGetComponent<Blink>(entity);
                blink && !combat::isDead(ecs, entity) && static_cast<int>(blink->timeLeft * blink->rate) % 2 == 1) {
                look.alpha *= blink->alpha;
            }
        }

        // The game's part of an entity's state for its shader (SHADERS.md, "Entity state"):
        //   health        0..1: current / max health (1 without Health)
        //   life          0..1: a projectile's life left (1 for anything else)
        //   invulnerable  1 while it can't be hurt, else 0
        void entityUniforms(engine::ecs::ECS& ecs, const engine::ecs::Entity entity,
                            const engine::graphics::ShaderEffect& effect) const override {
            const auto* health = ecs.tryGetComponent<combat::Health>(entity);
            if (effect.usesUniform("health")) {
                effect.setIfUsed("health", health && health->max > 0.f ? std::clamp(health->current / health->max, 0.f, 1.f)
                                                                       : 1.f);
            }
            if (effect.usesUniform("invulnerable")) {
                effect.setIfUsed("invulnerable", health && health->invulnerableFor > 0.f ? 1.f : 0.f);
            }
            if (effect.usesUniform("life")) {
                const auto* projectile = ecs.tryGetComponent<combat::Projectile>(entity);
                const float total = projectile ? projectile->lifeTime + projectile->age : 0.f;
                effect.setIfUsed("life", total > 0.f ? std::clamp(projectile->lifeTime / total, 0.f, 1.f) : 1.f);
            }
        }

        void overlays(engine::World& world, Batch& objects) override {
            iceBlocks(world, objects);
            bubbles(world, objects);
            healthBars(world, objects);
        }

    private:
        // how far it reaches from its middle, px (0 without a BoundingBox)
        static float reachOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::ecs::Transform& transform) {
            const auto* box = ecs.tryGetComponent<engine::physics::BoundingBox>(entity);
            if (!box) return 0.f;
            const auto size = box->bounds.size.componentWiseMul(transform.getScale());
            return std::max(std::abs(size.x), std::abs(size.y)) / 2.f;
        }

        // a ball around what has a Bubble, brighter towards its edge
        static void bubbles(engine::World& world, Batch& objects) {
            auto& ecs = world.getECS();
            sf::VertexArray balls(sf::PrimitiveType::Triangles);
            ecs.view<Bubble, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [&](const engine::ecs::Entity entity, const Bubble& bubble, const engine::ecs::Transform& transform) {
                    const float radius = bubble.radius > 0.f ? bubble.radius : reachOf(ecs, entity, transform) * 1.35f;
                    appendBubble(balls, transform.getPosition(), radius, bubble.color);
                });
            objects.addShape({}, balls, sf::Transform::Identity);
        }

        // around everything that is frozen, as big as it is
        static void iceBlocks(engine::World& world, Batch& objects) {
            auto& ecs = world.getECS();
            sf::VertexArray ice(sf::PrimitiveType::Triangles);
            ecs.view<combat::Slowed, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [&](const engine::ecs::Entity entity, const combat::Slowed& slowed, const engine::ecs::Transform& transform) {
                    if (!slowed.isFrozen()) return;
                    constexpr float Smallest = 9.f; // px, around a shot
                    appendIce(ice, transform.getPosition(), std::max(Smallest, reachOf(ecs, entity, transform) * 1.16f), entity);
                });
            objects.addShape({}, ice, sf::Transform::Identity);
        }

        // Health bars over damaged entities: every enemy (with its HealthBar's look, or the
        // default one), and anything else with a HealthBar; none while the gameplay
        // settings (a service of the world) say so.
        static void healthBars(engine::World& world, Batch& objects) {
            // none when the player turned them off (Settings -> GAMEPLAY)
            if (const auto* gameplay = world.getServices().find<saves::SettingsData::Gameplay>(); gameplay && !gameplay->health_bars) {
                return;
            }
            static const combat::HealthBar defaultBar;
            auto& ecs = world.getECS();
            sf::VertexArray bars(sf::PrimitiveType::Triangles);
            ecs.view<combat::Health, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [&](const engine::ecs::Entity entity, const combat::Health& health, const engine::ecs::Transform& transform) {
                    const auto* own = ecs.tryGetComponent<combat::HealthBar>(entity);
                    if (!own && !ecs.hasComponent<enemies::Enemy>(entity)) return;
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
    };
}

#endif //METEORSHIP_DRAWINGSYSTEM_H
