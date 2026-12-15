#ifndef METEORSHIP_COMBATEVENTS_H
#define METEORSHIP_COMBATEVENTS_H

// The fight's events, queued in the world's EventDispatcher during a step and handed to
// the EventBus after it (engine/Events/Event.h). Lua sees them as
// game.event_handler:on_<name> (game/Lua/GameEvents.h lists them for it).

#include "engine/ECS/Entity.h"

namespace ms::combat {
    // two hitboxes overlap (HitSystem); HitResponseSystem works out what that does
    struct HitDetected {
        engine::ecs::Entity first;
        engine::ecs::Entity second;
    };

    // any entity with Health reached zero; killer is NullEntity when unknown
    struct EntityDied {
        engine::ecs::Entity entity;
        engine::ecs::Entity killer;
    };

    // the player's health reached zero; the ship is NOT removed, the scene decides
    struct PlayerDied {
        engine::ecs::Entity entity;
    };

    // damage landed on an entity (dealDamage: shots, explosions, ramming, Lua's
    // ecs:damage); source is who is credited, NullEntity when nobody
    struct EntityDamaged {
        engine::ecs::Entity entity;
        engine::ecs::Entity source;
        float amount;
        bool critical;
    };
}

#endif //METEORSHIP_COMBATEVENTS_H
