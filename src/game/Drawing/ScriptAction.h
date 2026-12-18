#ifndef METEORSHIP_SCRIPTACTION_H
#define METEORSHIP_SCRIPTACTION_H

// effects.trigger(action [, entity [, x, y]]) from Lua: the effect list called `action`
// (actions.json, or the entity's "effects": "dash", "report_tick"...) played on the entity,
// at x, y or else where the entity is. Lua listeners hear it as on_script_action.

#include <SFML/System/Vector2.hpp>

#include "engine/Core/Name.h"
#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"

namespace ms::drawing {
    struct MS_EVENT ScriptAction {
        engine::core::Name action; // the effect list to play
        MS_LUA_MAYBE engine::ecs::Entity entity = engine::ecs::NullEntity;
        sf::Vector2f position;
        bool placed = false; // whether `position` says where; otherwise the entity's position
    };
}

#endif //METEORSHIP_SCRIPTACTION_H
