#ifndef METEORSHIP_WORLDEVENTS_H
#define METEORSHIP_WORLDEVENTS_H

// What happens to things out in space (raised with World::raise; see
// game/Combat/CombatEvents.h).

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"
#include "game/Content/ActionTable.h"

namespace ms::world {
    // a body was made from its kind (bodies.define): "spawn" effects
    struct MS_EVENT_WITH(.effects = "spawn") BodySpawned {
        engine::ecs::Entity entity;
        sf::Vector2f position;
    };

    // an enemy left far behind was brought back to the view's edge: "return" effects
    struct MS_EVENT_WITH(.effects = "return") EnemyReturned {
        engine::ecs::Entity entity;
    };

    // an enemy left far behind is removed (its definition says "when_far": "remove"):
    // "despawn" effects, while it is still there
    struct MS_EVENT_WITH(.effects = "despawn") EnemyDespawned {
        engine::ecs::Entity entity;
    };

    // Something crossed a black hole's horizon: "swallow" effects, the hole's own first;
    // then it dies or is removed.
    struct MS_EVENT_WITH(.effects = "swallow") Swallowed {
        engine::ecs::Entity entity;
        MS_LUA_MAYBE engine::ecs::Entity hole = engine::ecs::NullEntity;
        sf::Vector2f position;
        // the hole's own effects, looked at first; read only while the event is raised
        MS_LUA_HIDDEN const content::ActionTable* effects = nullptr;
    };
}

#endif //METEORSHIP_WORLDEVENTS_H
