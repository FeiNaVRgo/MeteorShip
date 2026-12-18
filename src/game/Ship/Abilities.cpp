#include "game/Ship/Abilities.h"

#include <boost/json.hpp>

#include "engine/Saves/Serialization.h"

namespace ms::ship {
    namespace {
        // what a saved run keeps of one ability
        struct SavedAbility {
            std::string name;
            float remaining = 0.f; // until it can be used again
            float active = 0.f;    // until its end call
        };
    }

    boost::json::value Abilities::saveState() const {
        std::vector<SavedAbility> saved;
        for (const auto& ability : list) {
            saved.push_back({.name = ability.name, .remaining = ability.remaining, .active = ability.active});
        }
        return engine::saves::encode(saved);
    }

    void Abilities::loadState(const boost::json::value& json) {
        for (const auto& [name, remaining, active] : engine::saves::decode<std::vector<SavedAbility>>(json)) {
            if (auto* ability = find(name)) {
                ability->remaining = std::max(0.f, remaining);
                // a running ability still ends (its end call undoes what its use did)
                ability->active = std::max(0.f, active);
            }
        }
    }
}
