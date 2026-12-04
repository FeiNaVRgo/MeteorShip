#ifndef METEORSHIP_COMPONENTMANAGER_H
#define METEORSHIP_COMPONENTMANAGER_H

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ECS/Entity.h"
#include "ECS/SparseSet.h"

namespace ms::ecs {
    // Owns one pool per component type. The pool type is a template, so the storage
    // can be swapped without touching the ECS:  BasicComponentManager<MyPool>.
    template<template<typename> class Pool = SparseSet>
    class BasicComponentManager {
        // indexed by componentTypeId; grows as types are first used. Ids are handed out
        // across all worlds, so a world's pools can have gaps (L3)
        std::vector<std::unique_ptr<IComponentPool>> componentPools;

    public:
        template<typename T>
        using PoolFor = Pool<T>;

        // Pools are made the first time a type is used, so every component type a
        // world has ever seen is cleaned up by removeAll. Nothing needs registering.
        template<typename T>
        Pool<T>& pool() {
            static_assert(ComponentPool<Pool<T>, T>, "the pool template must satisfy ecs::ComponentPool");
            const ComponentType id = componentTypeId<T>();
            if (id >= componentPools.size()) componentPools.resize(id + 1);
            if (!componentPools[id]) componentPools[id] = std::make_unique<Pool<T>>();
            return *static_cast<Pool<T>*>(componentPools[id].get());
        }

        // a type this world has never used reads as an empty pool
        template<typename T>
        const Pool<T>& pool() const {
            const ComponentType id = componentTypeId<T>();
            if (id >= componentPools.size() || !componentPools[id]) {
                static const Pool<T> empty;
                return empty;
            }
            return *static_cast<const Pool<T>*>(componentPools[id].get());
        }

        // T's pool, or nullptr when this world has none yet (views mark the pools they walk)
        template<typename T>
        [[nodiscard]] IComponentPool* existingPool() {
            const ComponentType id = componentTypeId<T>();
            return id < componentPools.size() ? componentPools[id].get() : nullptr;
        }

        // Throws, changing nothing, if a view is walking one of the entity's components:
        // a half-destroyed entity would be worse than either outcome.
        void removeAll(const Entity entity) {
            for (const auto& pool : componentPools) {
                if (pool && pool->walked() && pool->has(entity)) {
                    throw std::logic_error("can't destroy entity " + std::to_string(entity) +
                                           " while a view is walking its " + std::string(pool->componentName()) +
                                           " components; queue the removal (World::queueRemoval) instead");
                }
            }
            for (const auto& pool : componentPools) {
                if (pool && pool->has(entity)) pool->remove(entity);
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
