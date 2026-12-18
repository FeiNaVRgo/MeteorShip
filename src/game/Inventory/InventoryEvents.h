#ifndef METEORSHIP_INVENTORYEVENTS_H
#define METEORSHIP_INVENTORYEVENTS_H

// What happens to turrets, spells and pickups (raised with World::raise; see
// game/Combat/CombatEvents.h).

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"
#include "game/Content/ActionTable.h"

namespace ms::inventory {
    // A turret fired (the ship's or an enemy's), at its muzzle: "fire" effects, the turret's
    // own first (a muzzle flash), then the shooter's.
    struct MS_EVENT_WITH(.effects = "fire") TurretFired {
        engine::ecs::Entity entity; // who fired it
        sf::Vector2f position;      // the muzzle
        // the turret's own effects, looked at first; read while the event is raised (the
        // turret's definition keeps the table), never later
        MS_LUA_HIDDEN const content::ActionTable* effects = nullptr;
    };

    // a turret's deck recharged: "recharge" effects, the turret's own first
    struct MS_EVENT_WITH(.effects = "recharge") DeckRecharged {
        engine::ecs::Entity entity; // the turret (the ship's) or the enemy carrying it
        MS_LUA_HIDDEN const content::ActionTable* effects = nullptr; // as TurretFired's
    };

    // a pickup is about to vanish: "pickup_expiring" effects (it blinks by default)
    struct MS_EVENT_WITH(.effects = "pickup_expiring") PickupExpiring {
        engine::ecs::Entity entity;
    };

    // the ship picked up a spell or turret: "pickup" effects, on the ship
    struct MS_EVENT_WITH(.effects = "pickup") ItemPickedUp {
        engine::ecs::Entity entity; // the ship
    };

    // the ship picked up scrap: "pickup_scrap" effects, on the ship
    struct MS_EVENT_WITH(.effects = "pickup_scrap") ScrapPickedUp {
        engine::ecs::Entity entity; // the ship
        int amount = 0;             // scrap gained (after the pilot's scrap gain)
    };

    // an item was thrown out of the inventory (just spawned): "throw_item" effects, on it
    struct MS_EVENT_WITH(.effects = "throw_item") ItemThrown {
        engine::ecs::Entity entity; // the item lying in space
    };
}

#endif //METEORSHIP_INVENTORYEVENTS_H
