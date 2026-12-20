#ifndef METEORSHIP_PICKUP_H
#define METEORSHIP_PICKUP_H

#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/Entity.h"
#include "engine/Files/JsonMarks.h"

namespace ms::engine {
    class World;
}
namespace ms::inventory {
    class Item;
}

namespace ms::inventory {
    // What a custom pickup's on_collect gets (Lua: PickupContext).
    struct PickupContext {
        engine::World& world;
        engine::ecs::Entity pickup{}; // the pickup being collected
        engine::ecs::Entity ship{};   // the ship flying over it
        sf::Vector2f position{};
    };

    // Something lying in space: a spell or turret (an enemy's loot, or one thrown out of
    // the inventory), scrap for the shop, or one a script made (world:spawn_pickup).
    // Scrap and script pickups are collected by flying over them; magnetic ones also
    // drift towards a ship close by. Items (and script pickups with `interact`) wait for
    // the interact key (E) while the ship is close. Loot and scrap disappear after a while.
    // (Saved with its entity, all but the item itself and a script's function: a saved
    // item keeps its own state in saves::HeldItem.)
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .save = true) Pickup {
        // A spell or a turret, kept exactly as it was: a thrown spell keeps its uses
        // left, a thrown turret its spells and mana. Shared, so copies stay cheap.
        // nullptr for scrap and a script's pickup.
        MS_NOT_SAVED std::shared_ptr<const inventory::Item> item;
        int scrap = 0;          // above 0: scrap worth this much
        float lifeLeft = 15.f;  // seconds; Forever for things that stay (thrown items)
        MS_NOT_SAVED bool taken = false;
        bool magnetic = false;  // drifts to a ship within PickupTuning::magnetRadius (scrap does)
        // collected with the interact key (E) while the ship is within
        // PickupTuning::interactRadius, instead of by flying over it; the prompt names `label`
        bool interact = false;
        std::string label;
        sf::Vector2f velocity{}; // px/s; a thrown item glides out and slows down
        // A script's pickup: runs when the ship collects it instead of the item / scrap
        // handling; returns whether it was taken (false leaves it lying there).
        MS_NOT_SAVED std::function<bool(PickupContext&)> onCollect;

        static constexpr float Forever = std::numeric_limits<float>::infinity();
    };

    // How the ship collects things ("pickups" in player_ship.json).
    struct PickupTuning {
        MS_JSON_NAME("radius") MS_JSON_NOT_NEGATIVE float pickupRadius = 30.f; // px; flying this close collects it
        MS_JSON_NOT_NEGATIVE float blinkTime = 3.f;       // pickups blink for this long before they vanish
        MS_JSON_NOT_NEGATIVE float magnetRadius = 180.f;  // px; magnetic pickups drift in from this close
        MS_JSON_NOT_NEGATIVE float magnetSpeed = 420.f;   // px/s
        MS_JSON_HIDDEN float spinSpeed = 90.f;            // degrees/s
        MS_JSON_NOT_NEGATIVE float interactRadius = 70.f; // px; E picks up an item this close
        MS_JSON_NOT_NEGATIVE float throwSpeed = 360.f;    // px/s an item leaves the ship at when thrown
        MS_JSON_HIDDEN float glideDrag = 2.5f;            // a thrown item loses this fraction of its speed per second (roughly)
    };

    // On the ship: how it collects things, and the interact key. PickupSystem keeps
    // `inReach` up to date every step and collects it on the step after something
    // (E, in the main scene) sets `interactRequested`.
    struct PickupReach {
        PickupTuning tuning;
        // the item (or other interact pickup) E would collect now; check it is still alive
        std::optional<engine::ecs::Entity> inReach;
        bool interactRequested = false;
    };
}

#endif //METEORSHIP_PICKUP_H
