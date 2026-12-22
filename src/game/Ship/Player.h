//
// Created by iformat on 10/10/26.
//

#ifndef METEORSHIP_PLAYER_H
#define METEORSHIP_PLAYER_H

#include <functional>

#include "engine/ECS/Entity.h"
#include "engine/ECS/ComponentMark.h"
#include "engine/Files/JsonMarks.h"

namespace ms::engine {
    class World;
}
namespace ms::ship {
    // What a ship controller gets every step (Lua: ShipContext, with fly_default() and
    // forward() on top).
    struct ShipContext {
        engine::World& world;
        engine::ecs::Entity entity{}; // the ship
        float deltaTime = 0.f;
    };

    // "controller" in player_ship.json: flies the ship each step in place of the
    // built-in W/A/S/D handling (ship::flyWithKeyboard). Returns false when it
    // couldn't (its Lua function is missing or was switched off after an error), and
    // the built-in handling flies the ship instead, so it never becomes uncontrollable.
    using ShipController = std::function<bool(ShipContext&)>;

    // Ship handling, read from the ship's file (assets/ships/<id>.json) and changed by its pilot
    // and items (Ship/Traits.h). A saved run keeps it as it was, so an ability that doubled the
    // speed ends as it should.
    struct MS_COMPONENT_WITH(.save = true) Player {
        MS_JSON_NOT_NEGATIVE float thrust = 320.f;        // px/s² forward while W is held
        MS_JSON_NOT_NEGATIVE float reverseThrust = 140.f; // px/s² backward while S is held
        MS_JSON_NOT_NEGATIVE float turnRate = 180.f;      // degrees per second for A / D
        MS_JSON_ABOVE_ZERO float maxSpeed = 280.f;        // px/s
        // "controller" names its Lua function; empty: the built-in handling
        MS_LUA_HIDDEN MS_JSON_HIDDEN MS_NOT_SAVED ShipController controller;
    };
}

#endif //METEORSHIP_PLAYER_H
