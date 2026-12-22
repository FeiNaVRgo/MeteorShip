#include "game/Ship/Traits.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iterator>
#include <set>
#include <string_view>
#include <utility>

#include <boost/json.hpp>

#include "engine/Core/Log.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "engine/Saves/Archive.h"
#include "game/Combat/Damage.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Pilots/PilotStats.h"
#include "game/Ship/Controls.h"
#include "game/Ship/Player.h"
#include "game/Ship/TraitState.h"

namespace ms::ship {
    namespace {
        // Calls f(value in the component, the same one in ShipValues) for each the ship has.
        template<typename F>
        void eachValue(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, F&& f) {
            if (auto* player = ecs.tryGetComponent<Player>(ship)) {
                f(player->thrust, &ShipValues::thrust);
                f(player->reverseThrust, &ShipValues::reverseThrust);
                f(player->maxSpeed, &ShipValues::maxSpeed);
                f(player->turnRate, &ShipValues::turnRate);
            }
            if (auto* reach = ecs.tryGetComponent<inventory::PickupReach>(ship)) {
                f(reach->tuning.pickupRadius, &ShipValues::pickupRadius);
                f(reach->tuning.magnetRadius, &ShipValues::magnetRadius);
                f(reach->tuning.interactRadius, &ShipValues::interactRadius);
            }
        }

        // the values a save of the ship has (in its Health and Player), by their names in it
        constexpr std::array<std::pair<std::string_view, float ShipValues::*>, 5> SavedValues{{
            {"hull", &ShipValues::hull},
            {"thrust", &ShipValues::thrust},
            {"reverseThrust", &ShipValues::reverseThrust},
            {"maxSpeed", &ShipValues::maxSpeed},
            {"turnRate", &ShipValues::turnRate},
        }};

        // `value`, which the traits made `before`, now that they make it `now`
        float changed(const float value, const float before, const float now) {
            if (value == before || !(before > 0.f)) return now;
            return value * (now / before); // a script changed it: it keeps that
        }

        std::shared_ptr<GivenTrait> give(const NamedTrait& named) {
            return std::make_shared<GivenTrait>(
                GivenTrait{.id = named.id, .strength = named.strength, .trait = named.trait, .state = std::make_shared<TraitState>()});
        }

        // the first of the player's controls none of these abilities uses; empty when all are taken
        std::string freeControl(const std::vector<Ability>& abilities) {
            for (std::size_t index = 0;; ++index) {
                auto action = abilityAction(index);
                const auto uses = [&action](const Ability& ability) { return !ability.key && ability.action == action; };
                if (action.empty() || std::ranges::none_of(abilities, uses)) return action;
            }
        }

        // The abilities of the traits the ship has now: those it had stay as they are. Gives back
        // the others.
        std::vector<Ability> setAbilities(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, const Traits& traits) {
            std::vector<Ability> before;
            if (auto* abilities = ecs.tryGetComponent<Abilities>(ship)) before = std::exchange(abilities->list, {});
            std::vector<Ability> now;
            for (const auto& given : traits.all()) {
                for (const auto& ability : given->trait->abilities) {
                    const auto had = std::ranges::find_if(before, [&](const Ability& one) {
                        return one.owner == given && one.name == ability.name;
                    });
                    if (had != before.end()) {
                        now.push_back(std::move(*had));
                        before.erase(had);
                        continue;
                    }
                    // scripts and saves know an ability by its name
                    if (std::ranges::contains(now, ability.name, &Ability::name)) {
                        engine::log::writeOnce<engine::log::Level::Warn>(
                            given->id + " ability " + ability.name,
                            "{} has an ability '{}', which the ship has already; it is left out", given->id, ability.name);
                        continue;
                    }
                    auto added = ability;
                    added.owner = given;
                    if (!added.key && added.action.empty()) added.action = freeControl(now);
                    if (!added.key && added.action.empty()) {
                        engine::log::writeOnce<engine::log::Level::Warn>(
                            given->id + " no control " + ability.name,
                            "{}: no control is left for its ability '{}'; it can't be used", given->id, ability.name);
                        continue;
                    }
                    now.push_back(std::move(added));
                }
            }
            if (auto* abilities = ecs.tryGetComponent<Abilities>(ship)) abilities->list = std::move(now);
            else if (!now.empty()) ecs.addComponent<Abilities>(ship).list = std::move(now);
            return before;
        }

    }

    ShipStats statsOf(const GivenTrait& given) { return given.trait->stats.at(given.strength * (1.f + given.growth)); }

    float durationOf(const Ability& ability) { return ability.duration * (ability.owner ? ability.owner->strength : 1.f); }

    ShipValues valuesWith(const ShipValues& base, const ShipStats& stats) {
        auto values = base;
        // a ship always has some hull, or it would be lost before the run starts
        values.hull = std::max(1.f, base.hull * stats.hull);
        values.thrust *= stats.speed;
        values.reverseThrust *= stats.speed;
        values.maxSpeed = std::max(1.f, base.maxSpeed * stats.speed);
        values.turnRate *= stats.handling;
        values.pickupRadius *= stats.pickupRange;
        values.magnetRadius *= stats.pickupRange * stats.magnet;
        values.interactRadius *= stats.pickupRange;
        return values;
    }

    std::vector<std::shared_ptr<GivenTrait>> Traits::all() const {
        std::vector<std::shared_ptr<GivenTrait>> result;
        result.reserve(items.size() + 1);
        if (pilot) result.push_back(pilot);
        result.append_range(items);
        return result;
    }

    GivenTrait* Traits::find(const std::string_view id) const {
        for (const auto& given : all()) {
            if (given->id == id) return given.get();
        }
        return nullptr;
    }

    boost::json::value Traits::saveState() const {
        boost::json::object states;
        boost::json::object growths;
        auto kept = all();
        kept.append_range(gone);
        for (const auto& given : kept) try {
            if (given->growth != 0.f) growths[given->id] = given->growth;
            const auto& state = *given->state;
            auto json = state.table.valid() ? engine::scripting::toJson(state.table, given->id + " state") : state.saved;
            // (an empty table reads as an empty list)
            const bool empty = json.is_null() || (json.is_array() && json.as_array().empty());
            if (!empty) states[given->id] = std::move(json);
        } catch (const std::exception& error) {
            engine::log::writeOnce<engine::log::Level::Warn>(given->id + " state", "Not saved: {}", error.what());
        }
        boost::json::object values;
        for (const auto& [name, value] : SavedValues) values[name] = given.*value;
        boost::json::object saved{{"given", std::move(values)}, {"states", std::move(states)}};
        if (!growths.empty()) saved["growths"] = std::move(growths);
        return saved;
    }

    void Traits::loadState(const boost::json::value& json) {
        const engine::saves::Reader in(json);
        boost::json::object values;
        boost::json::object states;
        boost::json::object growths;
        in["given"] >> values;
        in["states"] >> states;
        in["growths"] >> growths;
        const engine::saves::Reader grown(growths);
        const engine::saves::Reader saved(values);
        for (const auto& [name, value] : SavedValues) saved[name] >> given.*value;
        for (const auto& one : all()) {
            if (const auto* state = states.if_contains(one->id)) *one->state = {.saved = *state, .table = {}};
            one->growth = 0.f;
            grown[one->id] >> one->growth;
        }
        // the rest is of those that were gone
        gone.clear();
        for (const auto& [id, state] : states) {
            if (find(id)) continue;
            auto one = give({.id = std::string(id), .trait = nullptr});
            *one->state = {.saved = state, .table = {}};
            grown[id] >> one->growth;
            gone.push_back(std::move(one));
        }
    }

    void startTraits(engine::ecs::ECS& ecs, const engine::ecs::Entity ship) {
        Traits traits;
        if (const auto* health = ecs.tryGetComponent<combat::Health>(ship)) traits.base.hull = health->max;
        eachValue(ecs, ship, [&](const float value, float ShipValues::* which) { traits.base.*which = value; });
        traits.given = traits.base;
        ecs.addComponent<Traits>(ship, std::move(traits));
    }

    void applyTraits(engine::ecs::ECS& ecs, const engine::ecs::Entity ship) {
        auto* traits = ecs.tryGetComponent<Traits>(ship);
        if (!traits) return;
        traits->total = {};
        for (const auto& given : traits->all()) traits->total *= statsOf(*given);
        const auto before = traits->given;
        const auto now = valuesWith(traits->base, traits->total);
        traits->given = now;
        eachValue(ecs, ship, [&](float& value, float ShipValues::* which) { value = changed(value, before.*which, now.*which); });
        if (auto* health = ecs.tryGetComponent<combat::Health>(ship)) {
            const float was = health->max;
            health->max = changed(was, before.hull, now.hull);
            if (health->current == was) health->current = health->max;
            else if (health->max != was && was > 0.f) health->current *= health->max / was;
        }
    }

    void setPilotTrait(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, NamedTrait pilot) {
        ecs.getComponent<Traits>(ship).pilot = give(pilot);
        (void)setAbilities(ecs, ship, ecs.getComponent<Traits>(ship));
        applyTraits(ecs, ship);
    }

    float strengthOf(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, const std::string_view id) {
        const auto* traits = ecs.tryGetComponent<Traits>(ship);
        const auto* given = traits ? traits->find(id) : nullptr;
        return given ? given->strength : 0.f;
    }

    void growTrait(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, const std::string_view id, const float growth) {
        const auto* traits = ecs.tryGetComponent<Traits>(ship);
        auto* given = traits ? traits->find(id) : nullptr;
        const float now = std::isfinite(growth) ? std::max(0.f, growth) : 0.f;
        if (!given || given->growth == now) return;
        given->growth = now;
        applyTraits(ecs, ship);
    }

    TraitChanges setItemTraits(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, const std::vector<NamedTrait>& items) {
        TraitChanges changes;
        auto* traits = ecs.tryGetComponent<Traits>(ship);
        if (!traits || (items.empty() && traits->items.empty())) return changes;
        auto before = std::exchange(traits->items, {});
        std::set<std::string> ids;
        for (const auto& item : items) {
            // two of one item are two traits: "relic:coolant" and "relic:coolant#2"
            auto named = item;
            for (int count = 2; !ids.insert(named.id).second; ++count) named.id = item.id + "#" + std::to_string(count);
            const auto had = std::ranges::find_if(before, [&](const auto& one) { return one->id == named.id; });
            if (had != before.end()) {
                (*had)->trait = named.trait;
                (*had)->strength = named.strength;
                traits->items.push_back(*had);
            } else {
                const auto once = std::ranges::find_if(traits->gone, [&](const auto& one) { return one->id == named.id; });
                auto given = give(named);
                if (once != traits->gone.end()) {
                    given->state = (*once)->state;
                    given->growth = (*once)->growth;
                    traits->gone.erase(once);
                }
                traits->items.push_back(std::move(given));
                changes.gained.push_back(traits->items.back());
            }
        }
        for (auto& one : before) {
            if (!std::ranges::contains(traits->items, one)) traits->gone.push_back(std::move(one));
        }
        changes.ended = setAbilities(ecs, ship, *traits); // (may add a component: `traits` is done with)
        std::erase_if(changes.ended, [](const Ability& ability) { return ability.active <= 0.f || !ability.end; });
        applyTraits(ecs, ship);
        return changes;
    }

    void runChanges(engine::World& world, const engine::ecs::Entity ship, const TraitChanges& changes) {
        // what its use did is undone, though it is gone
        for (const auto& ability : changes.ended) {
            AbilityContext context{.world = world, .entity = ship, .name = ability.name, .cooldown = ability.cooldown,
                                   .duration = durationOf(ability), .trait = ability.owner.get()};
            ability.end(context);
        }
        for (const auto& given : changes.gained) {
            if (!given->trait->onGain) continue;
            TraitContext context{.world = world, .ship = ship, .trait = given.get()};
            given->trait->onGain(context);
        }
    }

    ShipStats statsOf(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* traits = ecs.tryGetComponent<Traits>(entity);
        auto stats = traits ? traits->total : ShipStats{};
        if (const auto* pilot = ecs.tryGetComponent<pilots::PilotStats>(entity)) {
            stats.damage *= std::max(0.f, pilot->damage);
            stats.fireRate *= std::max(0.f, pilot->fireRate);
            stats.manaRecharge *= std::max(0.f, pilot->manaRecharge);
            stats.scrapGain *= std::max(0.f, pilot->scrapGain);
        }
        return stats;
    }

    void runTraits(engine::World& world, const engine::ecs::Entity ship, TraitHook Trait::* hook,
                   const engine::ecs::Entity victim, const int wave) {
        const auto* traits = world.getECS().tryGetComponent<Traits>(ship);
        if (!traits) return;
        for (const auto& given : traits->all()) { // a copy: a hook may change the ship's components
            if (!((*given->trait).*hook)) continue;
            TraitContext context{.world = world, .ship = ship, .victim = victim, .wave = wave, .trait = given.get()};
            ((*given->trait).*hook)(context);
        }
    }

    void updateTraits(engine::World& world, const engine::ecs::Entity ship, const float deltaTime) {
        const auto* traits = world.getECS().tryGetComponent<Traits>(ship);
        if (!traits) return;
        for (const auto& given : traits->all()) {
            const auto trait = given->trait;
            if (!trait->onUpdate) continue;
            TraitContext context{.world = world, .ship = ship, .deltaTime = deltaTime, .trait = given.get()};
            trait->onUpdate(context);
        }
    }

    void tellTraits(engine::World& world, const engine::ecs::Entity ship, const engine::EventType& type, const void* event) {
        const auto* traits = world.getECS().tryGetComponent<Traits>(ship);
        if (!traits) return;
        for (const auto& given : traits->all()) {
            for (const auto trait = given->trait; const auto& [heard, hook] : trait->onEvent) {
                if (heard != &type) continue;
                TraitContext context{.world = world, .ship = ship, .trait = given.get(), .eventType = &type, .event = event};
                hook(context);
            }
        }
    }

    namespace {
        // that hook of every trait `ship` has, while there is any damage left
        void changeDamage(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, std::function<void(combat::DamageContext&)> Trait::* hook,
                          combat::DamageContext& context) {
            const auto* traits = ecs.tryGetComponent<Traits>(ship);
            if (!traits) return;
            for (const auto& given : traits->all()) {
                if (!(context.amount > 0.f)) break;
                const auto trait = given->trait; // kept while its hook runs
                if (!((*trait).*hook)) continue;
                context.trait = given.get();
                ((*trait).*hook)(context);
            }
            context.trait = nullptr;
        }
    }

    void runDamageTraits(engine::ecs::ECS& ecs, combat::DamageContext& context) {
        changeDamage(ecs, context.entity, &Trait::onDamage, context);
    }

    void runDealDamageTraits(engine::ecs::ECS& ecs, combat::DamageContext& context) {
        changeDamage(ecs, context.source, &Trait::onDealDamage, context);
    }
}
