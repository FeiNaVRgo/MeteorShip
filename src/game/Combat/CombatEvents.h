#ifndef METEORSHIP_COMBATEVENTS_H
#define METEORSHIP_COMBATEVENTS_H

// The fight's events. Raised with World::raise: an event with `.effects` plays that effect
// list of actions.json at once (game/Drawing/Actions.h), then every event is queued and
// handed to the EventBus after the step, where Lua hears it as
// game.event_handler:on_<name> (engine/Events/EventMark.h).

#include <SFML/System/Vector2.hpp>

#include "engine/Core/Name.h"
#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"
#include "game/Combat/Damage.h"

namespace ms::combat {
    // two hitboxes overlap (HitSystem); HitResponseSystem works out what that does
    struct MS_EVENT HitDetected {
        engine::ecs::Entity first;
        engine::ecs::Entity second;
    };

    // Damage landed on an entity (dealDamage: shots, explosions, ramming, Lua's ecs:damage).
    // "hit" effects (the flash, the blink, the sound; "player_hit" for the ship), or those its
    // `action` names: "burn" for a hit of the fire it is on.
    struct MS_EVENT_WITH(.effects = "hit") EntityDamaged {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity source = engine::ecs::NullEntity;     // who is credited
        MS_LUA_MAYBE engine::ecs::Entity projectile = engine::ecs::NullEntity; // the shot that did it
        float amount = 0.f;                                                    // what landed
        bool critical = false;
        DamageType damageType = DamageType::Projectile;
        sf::Vector2f position; // where it landed
        engine::core::Name action{"hit"};
    };

    // a critical hit landed (after its EntityDamaged): "crit" effects
    struct MS_EVENT_WITH(.effects = "crit") CriticalHit {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity source = engine::ecs::NullEntity;
        float amount = 0.f;
        sf::Vector2f position;
    };

    // a hit took the entity down to LowHealthFraction of its health: "low_health" effects
    struct MS_EVENT_WITH(.effects = "low_health") LowHealth {
        engine::ecs::Entity entity;
        sf::Vector2f position;
    };

    // Any entity with Health reached zero (HealthSystem). "death" effects ("player_death"
    // for the ship), played while it is still there; it is removed after the step.
    struct MS_EVENT_WITH(.effects = "death") EntityDied {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity killer = engine::ecs::NullEntity; // nil in Lua when unknown
        sf::Vector2f position;
    };

    // the player's health reached zero (after its EntityDied); the ship is NOT removed, the scene decides
    struct MS_EVENT PlayerDied {
        engine::ecs::Entity entity;
    };

    // the entity can be hurt again: "invulnerable_end" effects
    struct MS_EVENT_WITH(.effects = "invulnerable_end") InvulnerabilityEnded {
        engine::ecs::Entity entity;
    };

    // ---- projectiles ----

    // a projectile was just fired: "launch" effects
    struct MS_EVENT_WITH(.effects = "launch") ProjectileLaunched {
        engine::ecs::Entity entity;
        sf::Vector2f position;
    };

    // a projectile landed on what it hit (after the hit's EntityDamaged): "impact" effects
    struct MS_EVENT_WITH(.effects = "impact") ProjectileImpact {
        engine::ecs::Entity entity;                                        // the projectile
        MS_LUA_MAYBE engine::ecs::Entity source = engine::ecs::NullEntity; // who fired it
        engine::ecs::Entity target = engine::ecs::NullEntity;              // what it hit
        sf::Vector2f position;
    };

    // a projectile with a radius went off: "explode" effects, their sprites grown with the blast
    struct MS_EVENT_WITH(.effects = "explode") ProjectileExploded {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity source = engine::ecs::NullEntity;
        float radius = 0.f; // its reach, px
        float scale = 1.f;  // what its sprite effects are scaled by
        sf::Vector2f position;
    };

    // a projectile's life or timer ran out (a fizzle, a fade): "expire" effects
    struct MS_EVENT_WITH(.effects = "expire") ProjectileExpired {
        engine::ecs::Entity entity;
    };

    // a trigger projectile released its payload: "release" effects
    struct MS_EVENT_WITH(.effects = "release") PayloadReleased {
        engine::ecs::Entity entity;
        sf::Vector2f position;
    };
}

#endif //METEORSHIP_COMBATEVENTS_H
