#ifndef METEORSHIP_DEALDAMAGE_H
#define METEORSHIP_DEALDAMAGE_H

// Dealing damage. Every source goes through dealDamage: projectile hits, explosions,
// enemies touching the ship, and Lua (ecs:damage). That keeps kill credit and the
// "hit" / "crit" actions (the hit flash and sound) the same for all of them.
//
// This is also where future damage rules belong, so they apply to every source at
// once: resistances by DamageType, an on_damage Lua hook, an EntityDamaged event.

#include <optional>

#include <SFML/System/Vector2.hpp>

#include "engine/Core/Name.h"
#include "game/Combat/Damage.h"
#include "game/Combat/Projectile.h"
#include "engine/ECS/ECS.h"

namespace ms::engine {
    class World;
}
namespace ms::combat {
    // a hit that takes health from above this share of the maximum to at or below it
    // triggers "low_health" on the target
    inline constexpr float LowHealthFraction = 0.3f;

    struct DamageInfo {
        // how much health it takes; must be above 0 (crits already multiplied in)
        float amount = 0.f;
        // Who is responsible: credited with the kill (Health::lastAttacker, then
        // EntityDied::killer). A projectile stands for whoever fired it.
        // NullEntity when nobody is.
        engine::ecs::Entity source = engine::ecs::NullEntity;
        // what kind of damage; reserved for resistances, every type does full damage
        DamageType type = DamageType::Projectile;
        // where it landed, for the "hit" and "crit" actions; the target's position if unset
        std::optional<sf::Vector2f> position;
        // a critical hit, which also triggers the "crit" action
        bool critical = false;
        // the action it triggers on the target: "hit", or "burn" for what a fire does
        engine::core::Name effects{"hit"};
    };

    // The entity credited with damage dealt by `source`: a projectile's owner, or else
    // the source itself (NullEntity stays NullEntity).
    [[nodiscard]] inline engine::ecs::Entity responsibleFor(engine::ecs::ECS& ecs, const engine::ecs::Entity source) {
        if (const auto* projectile = ecs.tryGetComponent<Projectile>(source)) return projectile->owner;
        return source;
    }

    // Takes damage.amount from the target's Health, credits damage.source and triggers
    // its effects ("hit", and "crit" for a critical hit), which in actions.json flash the
    // target, make the ship blink and play the hit sound.
    // Returns true when the damage landed. False, with nothing changed, when the target
    // is gone, has no Health, is already dead or invulnerable, or the amount isn't
    // above 0.
    //
    // It runs action effects, which may add entities: don't hold component references
    // across the call.
    bool dealDamage(engine::World& world, engine::ecs::Entity target, const DamageInfo& damage);
}

#endif //METEORSHIP_DEALDAMAGE_H
