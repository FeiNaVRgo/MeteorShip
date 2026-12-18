#ifndef METEORSHIP_COMBATEVENTS_H
#define METEORSHIP_COMBATEVENTS_H

// The fight's events, queued in the world's EventDispatcher during a step and handed to
// the EventBus after it (engine/Events/Event.h). Marked MS_EVENT, so Lua sees them as
// game.event_handler:on_<name> (engine/Events/EventMark.h).

#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"

namespace ms::combat {
    // two hitboxes overlap (HitSystem); HitResponseSystem works out what that does
    struct MS_EVENT HitDetected {
        engine::ecs::Entity first;
        engine::ecs::Entity second;
    };

    // any entity with Health reached zero; killer is NullEntity when unknown
    struct MS_EVENT EntityDied {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity killer;
    };

    // the player's health reached zero; the ship is NOT removed, the scene decides
    struct MS_EVENT PlayerDied {
        engine::ecs::Entity entity;
    };

    // damage landed on an entity (dealDamage: shots, explosions, ramming, Lua's
    // ecs:damage); source is who is credited, NullEntity when nobody
    struct MS_EVENT EntityDamaged {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity source;
        float amount;
        bool critical;
    };
}

#endif //METEORSHIP_COMBATEVENTS_H
