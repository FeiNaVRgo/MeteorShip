#ifndef METEORSHIP_DRAWINGSYSTEM_H
#define METEORSHIP_DRAWINGSYSTEM_H

#include <algorithm>
#include <cstdint>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/Graphics/DebugDraw.h"
#include "engine/Graphics/SpriteRenderSystem.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Combat/Health.h"
#include "game/Combat/HealthBar.h"
#include "game/Combat/Projectile.h"
#include "game/Combat/Queries.h"
#include "game/Drawing/GravityLensDrawing.h"
#include "game/Drawing/Tint.h"
#include "game/Enemies/Enemy.h"
#include "game/Saves/SettingsData.h"

namespace ms::drawing {
    // The engine's sprite drawing (engine/Graphics/SpriteRenderSystem.h) with what is
    // MeteorShip's: the gravity lenses bend the starfield before anything is drawn, tints
    // and blinks (Tint.h) change how sprites look, shaders read health and a shot's life,
    // and health bars go over damaged enemies.
    class DrawingSystem : public engine::graphics::SpriteRenderSystem {
    protected:
        void beforeEntities(engine::World& world) override { drawGravityLenses(world); }

        // a tint draws the sprite in its colour and makes it glow; a blink dims it in its
        // dim half (a wreck doesn't blink)
        void adjustLook(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const engine::graphics::Drawable&,
                        EntityLook& look) const override {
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

        // Health bars over damaged entities: every enemy (with its HealthBar's look, or the
        // default one), and anything else with a HealthBar; none while the gameplay
        // settings (a service of the world) say so.
        void overlays(engine::World& world, Batch& objects) override {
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
