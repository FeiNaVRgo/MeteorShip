#ifndef METEORSHIP_SAVEDENTITY_H
#define METEORSHIP_SAVEDENTITY_H

// An entity as a save keeps it: its Recipe (engine/ECS/Recipe.h) and every component on
// it its mark keeps (.save = true, engine/ECS/ComponentMark.h), as JSON by component name.
// An unloading chunk stores one this way (Spatial/ChunkStore.h), and a saved run on disk
// holds them. Loading is the game's: make the entity from its recipe
// (Spatial/EntityMakers.h), then loadComponents to put the rest back.
//
//   if (auto saved = saves::saveEntity(ecs, rock)) out["rock"] << *saved;
//   ...
//   const auto made = makers.make(makers.recipeOf(saved));
//   saves::loadComponents(ecs, made, saved.components);
//   const auto where = saves::savedComponent<ecs::Transform>(saved); // one, without an entity

#include <optional>
#include <string_view>

#include <boost/json.hpp>

#include "engine/ECS/ComponentInfo.h"
#include "engine/ECS/ECS.h"
#include "engine/ECS/Recipe.h"

namespace ms::engine::saves {
    struct SavedEntity {
        ecs::Recipe recipe;
        boost::json::object components; // "Health": {...}, by the components' C++ names
    };

    // The entity's recipe and saved components; nullopt when it has no Recipe.
    [[nodiscard]] std::optional<SavedEntity> saveEntity(ecs::ECS& ecs, ecs::Entity entity);

    // Only its saved components, for an entity that is made again another way (the
    // player's ship, made from the run's pilot): loadComponents puts them back.
    [[nodiscard]] boost::json::object saveComponents(ecs::ECS& ecs, ecs::Entity entity);

    // Puts saved components on the entity: over the ones it has (only their saved fields),
    // and as new ones (from their default) where it has none. A component this build
    // doesn't know, or that doesn't fit, is left out (logged once).
    void loadComponents(ecs::ECS& ecs, ecs::Entity entity, const boost::json::object& components);

    // One saved component, read into a T made from its default; nullopt when the entity
    // had none (or it doesn't fit, logged): what the game needs to make the entity again
    // (where it was, before loadComponents puts it there)
    template<typename T>
    [[nodiscard]] std::optional<T> savedComponent(const SavedEntity& saved) {
        const auto* info = ecs::componentInfo<T>();
        if (!info || !info->load) return std::nullopt;
        const auto* json = saved.components.if_contains(boost::json::string_view(info->name.data(), info->name.size()));
        if (!json) return std::nullopt;
        T value{};
        try {
            info->load(*json, &value);
        } catch (const std::exception&) {
            return std::nullopt;
        }
        return value;
    }
}

#endif //METEORSHIP_SAVEDENTITY_H
