#ifndef METEORSHIP_TRAITS_H
#define METEORSHIP_TRAITS_H

// Traits: what the ship's pilot and the items it holds do for it. A Trait is stats, abilities
// and hooks that run on what happens in the run; the ship has its pilot's first, then its
// items' (game/Items/ItemTraits.h), and everything here works the same for either.
//
//   pilots.define("vex", { stats = { speed = 1.2 }, on_kill = ... })            its pilot's
//   "stats": { "speed": 1.2 }, "behavior": { "on_kill": "name" }                an item's file
//
// Nothing adds up over time. Whenever the traits change, the ship's own values (hull, thrust,
// how far it reaches...) are worked out afresh from its file's, and the rest (damage, fire
// rate...) is asked for when it matters: statsOf. So a trait that comes, goes, or is loaded
// again with a saved run counts exactly once.

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <boost/json/fwd.hpp>

#include "engine/ECS/ComponentMark.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Entity.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/ShipStats.h"

namespace ms::engine {
    struct EventType;
    class World;
}
namespace ms::combat {
    struct DamageContext;
}

namespace ms::ship {
    struct GivenTrait;
    struct TraitState; // Ship/TraitState.h

    // What a trait's hooks get (Lua: TraitContext).
    struct TraitContext {
        engine::World& world;
        engine::ecs::Entity ship{};
        MS_LUA_MAYBE engine::ecs::Entity victim = engine::ecs::NullEntity; // on_kill: what was killed
        int wave = 0;                                                      // on_wave_started: the wave
        float deltaTime = 0.f;                                             // on_update: s since the last
        const GivenTrait* trait = nullptr; // whose hook this is
        // a game event's hook: the event, which Lua gets as a table (context.event)
        MS_LUA_HIDDEN const engine::EventType* eventType = nullptr;
        MS_LUA_HIDDEN const void* event = nullptr;
    };

    using TraitHook = std::function<void(TraitContext&)>;

    // What a pilot or an item does for the ship. Shared by every copy of the item, so it is
    // never changed once it is made.
    struct Trait {
        ShipStats stats;
        // as they go on the ship: what they do, and the key or control each names; one that
        // names neither gets the first of the player's controls that no other ability has
        std::vector<Ability> abilities;

        TraitHook onGain;        // the ship got it (a pilot's on_start: the run began)
        TraitHook onKill;        // the ship killed an enemy
        TraitHook onWaveStarted; // a wave began
        TraitHook onUpdate;      // every step
        // The ship is about to deal damage, by a shot, a blast, a fire or anything else it is
        // credited with: after the target's resistances and before the target's own on_damage.
        std::function<void(combat::DamageContext&)> onDealDamage;
        // The ship is about to take damage: after its file's own on_damage (or the one Lua set),
        // each on what the one before it left.
        std::function<void(combat::DamageContext&)> onDamage;
        // any other game event, for every one that happens, whoever it is about
        std::vector<std::pair<const engine::EventType*, TraitHook>> onEvent;

        // the hooks with a name of their own, by that name (Lua/TraitHooks.h reads them all)
        static constexpr std::array<std::pair<std::string_view, TraitHook Trait::*>, 4> slots{{
            {"on_gain", &Trait::onGain},
            {"on_kill", &Trait::onKill},
            {"on_wave_started", &Trait::onWaveStarted},
            {"on_update", &Trait::onUpdate},
        }};
    };

    // One the ship has now. In Lua every hook and ability finds its own as context.trait:
    // its id, its strength, its growth, and `state`, a table the script keeps what it likes in. The
    // table is saved with the run, so it holds only numbers, strings, booleans and tables of them.
    struct GivenTrait {
        std::string id;        // "pilot:vex"; an item's kind and id, "relic:coolant"
        float strength = 1.f;  // how much of the good in it counts: at 1.5 its stats give half as much again
        // How much its stats grew during the run (growTrait), on top of its strength: at 1 they
        // give twice as much. Saved with the run.
        float growth = 0.f;
        MS_LUA_HIDDEN std::shared_ptr<const Trait> trait;
        MS_LUA_HIDDEN std::shared_ptr<TraitState> state;
    };

    // a trait and what to call it, for setItemTraits
    struct NamedTrait {
        std::string id;
        std::shared_ptr<const Trait> trait;
        float strength = 1.f;
    };

    // what its stats are worth now, by its strength and how much they grew
    [[nodiscard]] ShipStats statsOf(const GivenTrait& given);

    // How long that ability runs once it is used: its duration, by the strength of the trait that
    // gave it.
    [[nodiscard]] float durationOf(const Ability& ability);

    // what the stats change of the ship itself
    struct ShipValues {
        float hull = 0.f; // Health::max
        float thrust = 0.f;
        float reverseThrust = 0.f;
        float maxSpeed = 0.f;
        float turnRate = 0.f;
        float pickupRadius = 0.f;
        float magnetRadius = 0.f;
        float interactRadius = 0.f;

        friend bool operator==(const ShipValues&, const ShipValues&) = default;
    };

    // the ship as those stats make it; it always has some hull and can always move
    [[nodiscard]] ShipValues valuesWith(const ShipValues& base, const ShipStats& stats);

    // On the ship from when it is made (startTraits).
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .save = true) Traits {
        ShipValues base;  // as its file makes it
        ShipValues given; // as the traits last made it
        std::shared_ptr<GivenTrait> pilot; // nullptr for a ship without one
        std::vector<std::shared_ptr<GivenTrait>> items; // in the order the inventory lists them
        // Those of items it had and hasn't now, for their state and growth: one that comes back goes
        // on where it was (a shape of the reactor opened and closed again is no new one).
        std::vector<std::shared_ptr<GivenTrait>> gone;
        ShipStats total; // all their stats together

        // the pilot's, then the items'
        [[nodiscard]] std::vector<std::shared_ptr<GivenTrait>> all() const;

        // the one with that id; nullptr when the ship hasn't got it
        [[nodiscard]] GivenTrait* find(std::string_view id) const;

        // A saved run keeps every trait's state and growth by its id, and what the traits had made of
        // the hull and the handling: those are saved with the ship, and this tells what a script
        // changed (which stays) from what follows the files. The rest comes from the pilot and
        // the items again.
        [[nodiscard]] boost::json::value saveState() const;
        void loadState(const boost::json::value& json);
    };

    // Gives a ship just made its Traits, none so far: what it has now is what its file makes it.
    void startTraits(engine::ecs::ECS& ecs, engine::ecs::Entity ship);

    void setPilotTrait(engine::ecs::ECS& ecs, engine::ecs::Entity ship, NamedTrait pilot);

    // what is left to run after the traits changed
    struct TraitChanges {
        std::vector<std::shared_ptr<GivenTrait>> gained;
        std::vector<Ability> ended; // still running, of a trait that is gone
    };
    // These are the ship's items' traits now, whatever they were, each as strong as it says: one
    // with an id it has or once had keeps its state, and one it has its abilities' time left. No script runs (a saved run
    // being loaded wants none); runChanges does that.
    [[nodiscard]] TraitChanges setItemTraits(engine::ecs::ECS& ecs, engine::ecs::Entity ship,
                                             const std::vector<NamedTrait>& items);
    // the end calls of abilities that went while they ran, then on_gain of what is new
    void runChanges(engine::World& world, engine::ecs::Entity ship, const TraitChanges& changes);

    // how strong the ship's trait with that id is; 0 when it hasn't got it
    [[nodiscard]] float strengthOf(engine::ecs::ECS& ecs, engine::ecs::Entity ship, std::string_view id);

    // That trait's stats give this much more from now on (0: as its file says; never less).
    // Nothing happens when the ship hasn't got it. In Lua a hook's context:grow(growth).
    void growTrait(engine::ecs::ECS& ecs, engine::ecs::Entity ship, std::string_view id, float growth);

    // Works out all their stats together, and the ship's own values with them, again. What a script
    // changed since keeps that change, in proportion, and so does damage to the hull: 80% of it stays 80%.
    void applyTraits(engine::ecs::ECS& ecs, engine::ecs::Entity ship);

    // The stats asked for when they matter (damage, fireRate, manaRecharge, scrapGain): the
    // pilot's as they are now (PilotStats) and the items'. All 1 for anything but the ship.
    [[nodiscard]] ShipStats statsOf(engine::ecs::ECS& ecs, engine::ecs::Entity entity);

    // ---- running their hooks, the pilot's first ----
    void runTraits(engine::World& world, engine::ecs::Entity ship, TraitHook Trait::* hook,
                   engine::ecs::Entity victim = engine::ecs::NullEntity, int wave = 0);
    // on_<event> of those that have one for it
    void tellTraits(engine::World& world, engine::ecs::Entity ship, const engine::EventType& type, const void* event);
    // on_update
    void updateTraits(engine::World& world, engine::ecs::Entity ship, float deltaTime);
    // on_damage of what is about to take it, while there is any left to take
    void runDamageTraits(engine::ecs::ECS& ecs, combat::DamageContext& context);
    // on_deal_damage of who is credited with it (context.source)
    void runDealDamageTraits(engine::ecs::ECS& ecs, combat::DamageContext& context);
}

#endif //METEORSHIP_TRAITS_H
