#include "engine/Saves/SavedEntity.h"

#include <exception>
#include <string>

#include "engine/Core/Log.h"

namespace ms::engine::saves {
    std::optional<SavedEntity> saveEntity(ecs::ECS& ecs, const ecs::Entity entity) {
        const auto* recipe = ecs.tryGetComponent<ecs::Recipe>(entity);
        if (!recipe) return std::nullopt;
        return SavedEntity{.recipe = *recipe, .components = saveComponents(ecs, entity)};
    }

    boost::json::object saveComponents(ecs::ECS& ecs, const ecs::Entity entity) {
        boost::json::object components;
        if (!ecs.isEntityAlive(entity)) return components;
        for (const auto& info : ecs::ComponentRegistry::instance().components()) {
            if (!info->save) continue;
            if (const void* component = ecs.tryGetComponent(*info, entity)) {
                components[boost::json::string_view(info->name.data(), info->name.size())] = info->save(component);
            }
        }
        return components;
    }

    void loadComponents(ecs::ECS& ecs, const ecs::Entity entity, const boost::json::object& components) {
        if (!ecs.isEntityAlive(entity)) return;
        for (const auto& [key, json] : components) {
            const std::string_view name(key.data(), key.size());
            const auto* info = ecs::ComponentRegistry::instance().find(name);
            if (!info || !info->load) {
                log::writeOnce<log::Level::Warn>("saved component " + std::string(name),
                                                 "A saved entity has a component '{}' this build doesn't keep; it is left out", name);
                continue;
            }
            void* component = ecs.tryGetComponent(*info, entity);
            if (!component) {
                if (!info->ops.construct) continue; // no default to start one from
                component = ecs.addComponent(*info, entity);
            }
            try {
                info->load(json, component);
            } catch (const std::exception& error) {
                log::writeOnce<log::Level::Warn>("saved component broken " + std::string(name),
                                                 "A saved {} can't be read ({}); it keeps what it had", name, error.what());
            }
        }
    }
}
