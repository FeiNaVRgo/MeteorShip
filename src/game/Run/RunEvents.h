#ifndef METEORSHIP_RUNEVENTS_H
#define METEORSHIP_RUNEVENTS_H

// The run's events (raised with World::raise; see game/Combat/CombatEvents.h).

#include "engine/Core/Name.h"
#include "engine/ECS/Entity.h"
#include "engine/Events/EventMark.h"

namespace ms::run {
    // a wave began (the first is 1); WaveSpawner raises it: "wave_start" effects
    struct MS_EVENT_WITH(.effects = "wave_start") WaveStarted {
        int wave;
    };

    // a wave was cleared and the shop opened: "shop_open" effects
    struct MS_EVENT_WITH(.effects = "shop_open") ShopOpened {
        int wave = 0;
    };

    // something was bought in the shop: "shop_buy" effects
    struct MS_EVENT_WITH(.effects = "shop_buy") ItemBought {
        int price = 0;
    };

    // the shop repaired the ship's hull: "shop_repair" effects, on the ship
    struct MS_EVENT_WITH(.effects = "shop_repair") HullRepaired {
        engine::ecs::Entity entity; // the ship
    };

    // the save file unlocked something during the run (its toast shows): "unlock" effects
    struct MS_EVENT_WITH(.effects = "unlock") Unlocked {
        engine::core::Name kind; // "pilot", "turret", "spell"
        engine::core::Name id;
    };
}

#endif //METEORSHIP_RUNEVENTS_H
