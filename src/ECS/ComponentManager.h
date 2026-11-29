#ifndef METEORSHIP_COMPONENTMANAGER_H
#define METEORSHIP_COMPONENTMANAGER_H

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <utility>
#include <vector>

#include "ECS/Entity.h"
#include "ECS/SparseSet.h"

namespace ms::ecs {
    // Owns one pool per component type. The pool type is a template, so the storage
    // can be swapped without touching the ECS:  BasicComponentManager<MyPool>.
    template<template<typename> class Pool = SparseSet>
    class BasicComponentManager {
        std::array<std::unique_ptr<IComponentPool>, MaxComponents> componentPools{};
        // one past the highest type id that has a pool. Ids are handed out across all
        // worlds, so a world's pools can have gaps below this (L3)
        ComponentType poolEnd = 0;

        template<typename T>
        static ComponentType checkedId() {
            const ComponentType id = componentTypeId<T>();
            if (id >= MaxComponents) {
                throw std::runtime_error("Too many component types (the limit is " + std::to_string(MaxComponents) +
                                         "); can't add " + typeid(T).name() + ". Raise MaxComponents in Entity.h");
            }
            return id;
        }

    public:
        template<typename T>
        using PoolFor = Pool<T>;

        // Pools are made the first time a type is used, so every component type a
        // world has ever seen is cleaned up by removeAll. Nothing needs registering.
        template<typename T>
        Pool<T>& pool() {
            static_assert(ComponentPool<Pool<T>, T>, "the pool template must satisfy ecs::ComponentPool");
            const ComponentType id = checkedId<T>();
            if (!componentPools[id]) {
                componentPools[id] = std::make_unique<Pool<T>>();
                poolEnd = std::max<ComponentType>(poolEnd, static_cast<ComponentType>(id + 1));
            }
            return *static_cast<Pool<T>*>(componentPools[id].get());
        }

        // a type this world has never used reads as an empty pool
        template<typename T>
        const Pool<T>& pool() const {
            const ComponentType id = componentTypeId<T>();
            if (id >= MaxComponents || !componentPools[id]) {
                static const Pool<T> empty;
                return empty;
            }
            return *static_cast<const Pool<T>*>(componentPools[id].get());
        }

        void removeAll(const Entity entity) const {
            for (ComponentType type = 0; type < poolEnd; ++type) {
                if (componentPools[type] && componentPools[type]->has(entity)) componentPools[type]->remove(entity);
            }
        }

        // optional: makes the pool up front (it is made on first use anyway)
        template<typename T>
        void registerComponent() { (void)pool<T>(); }

        template<typename T, typename... Args>
        T& add(const Entity entity, Args&&... args) { return pool<T>().emplace(entity, std::forward<Args>(args)...); }

        template<typename T>
        [[nodiscard]] bool has(const Entity entity) const { return pool<T>().has(entity); }

        template<typename T>
        T& get(const Entity entity) { return pool<T>().get(entity); }

        template<typename T>
        T* tryGet(const Entity entity) { return pool<T>().tryGet(entity); }

        template<typename T>
        void remove(const Entity entity) { pool<T>().remove(entity); }

        template<typename T>
        [[nodiscard]] const std::vector<Entity>& entitiesWith() const { return pool<T>().entities(); }
    };

    using ComponentManager = BasicComponentManager<>;
}

#endif //METEORSHIP_COMPONENTMANAGER_H
