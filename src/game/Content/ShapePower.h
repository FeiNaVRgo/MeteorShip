#ifndef METEORSHIP_SHAPEPOWER_H
#define METEORSHIP_SHAPEPOWER_H

// What a closed shape of the reactor board (Run/Reactor.h) does for the ship: a trait
// (Ship/Traits.h), one file each in assets/reactor (CUSTOM_ENTITIES.md, Shape powers):
//
//   { "id": "fire_triangle", "origin": "fire", "corners": 3,
//     "name": "Combustion", "description": "Enemies you kill explode for {10} damage.",
//     "script": "scripts/lua/reactor/fire.lua", "behavior": { "on_kill": "combust" } }
//
// A shape has its own power and those of its origin with fewer corners; how strong each is, is
// run::powersOf's to say. The ship has it as the trait "shape:<id>".

#include <memory>
#include <string>

#include "engine/Files/JsonMarks.h"
#include "game/Items/Relic/Relic.h"

namespace ms::ship {
    struct Trait;
}

namespace ms::content {
    struct ShapePower {
        MS_JSON_REQUIRED std::string id;
        MS_JSON_REQUIRED std::string name;
        MS_JSON_REQUIRED std::string description; // a number in {} grows with its strength (inventory::textAt)
        MS_JSON_REQUIRED inventory::RelicOrigin origin = inventory::RelicOrigin::Fire;
        MS_JSON_REQUIRED int corners = 3;
        // never nullptr: one that does nothing by itself (another's script asks how strong it is,
        // context:strength_of) has an empty one
        MS_JSON_HIDDEN std::shared_ptr<const ship::Trait> trait;
    };
}

#endif //METEORSHIP_SHAPEPOWER_H
