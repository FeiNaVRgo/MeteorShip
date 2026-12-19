#include "engine/Spatial/EntityMakers.h"

#include <stdexcept>
#include <utility>

#include "engine/Core/Log.h"
#include "engine/ECS/Transform.h"
#include "engine/Physics/Rigidbody.h"

namespace ms::engine::spatial {
    void EntityMakers::add(std::string kind, EntityMaker maker) {
        if (kind.empty()) throw std::logic_error("EntityMakers::add: a kind needs a name");
        if (!maker.make) throw std::logic_error("EntityMakers::add: the kind '" + kind + "' has no make");
        const auto [entry, added] = makers.try_emplace(std::move(kind), std::move(maker));
        if (!added) throw std::logic_error("EntityMakers::add: the kind '" + entry->first + "' is there already");
    }

    ecs::Entity EntityMakers::make(const EntityRecipe& recipe) const {
        const auto found = makers.find(recipe.kind);
        if (found == makers.end()) {
            log::writeOnce<log::Level::Warn>("recipe kind " + recipe.kind,
                                             "Nothing makes things of kind '{}' (a structure's piece or a saved run's); "
                                             "they are left out", recipe.kind);
            return ecs::NullEntity;
        }
        return found->second.make(recipe);
    }

    EntityRecipe EntityMakers::recipeOf(const saves::SavedEntity& saved) const {
        EntityRecipe recipe{.kind = saved.recipe.kind, .id = saved.recipe.id, .scale = saved.recipe.scale,
                            .seed = saved.recipe.seed};
        if (const auto transform = saves::savedComponent<ecs::Transform>(saved)) {
            recipe.position = transform->getPosition();
            recipe.rotation = transform->getRotation().asDegrees();
        }
        if (const auto body = saves::savedComponent<physics::Rigidbody>(saved)) {
            recipe.velocity = body->velocity;
            recipe.spin = body->spin;
        }
        if (const auto found = makers.find(recipe.kind); found != makers.end() && found->second.dataOf) {
            recipe.data = found->second.dataOf(saved);
        }
        return recipe;
    }
}
