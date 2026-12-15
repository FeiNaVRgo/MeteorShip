#ifndef METEORSHIP_GAMEEVENTS_H
#define METEORSHIP_GAMEEVENTS_H

// Every event the game raises, for Lua: events.<Name>, Event:<name>() and
// game.event_handler:on_<name> (lua_event_bindings.cpp). The engine's own events and the
// window's are bound next to these. A new event goes here too: at startup the game logs
// every event C++ uses that Lua can't see.

#include "engine/Core/TypeList.h"
#include "game/Combat/CombatEvents.h"
#include "game/Enemies/EnemyEvents.h"
#include "game/Run/RunEvents.h"

namespace ms::lua {
    using GameEventTypes = engine::core::TypeList<combat::HitDetected, combat::EntityDied, combat::PlayerDied,
                                                  combat::EntityDamaged, enemies::EnemySpawned, run::WaveStarted>;
}

#endif //METEORSHIP_GAMEEVENTS_H
