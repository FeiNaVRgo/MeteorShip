#ifndef METEORSHIP_COMPONENTMANAGER_H
#define METEORSHIP_COMPONENTMANAGER_H

#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "engine/ECS/ComponentInfo.h"
#include "engine/ECS/Entity.h"
#include "engine/ECS/SparseSet.h"

namespace ms::engine::ecs {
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
            noteComponentUse<T>(); // a marked T is described (engine/ECS/ComponentInfo.h)
            const ComponentType id = componentTypeId<T>();
            if (id >= componentPools.size()) componentPools.resize(id + 1);
            if (!componentPools[id]) componentPools[id] = std::make_unique<Pool<T>>();
            return *static_cast<Pool<T>*>(componentPools[id].get());
        }

        // a type this world has never used reads as an empty pool
        template<typename T>
        const Pool<T>& pool() const {
            noteComponentUse<T>();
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
            noteComponentUse<T>();
            const ComponentType id = componentTypeId<T>();
            return id < componentPools.size() ? componentPools[id].get() : nullptr;
        }

        // The same for code that only has a component's description (the Lua bindings).
        // existingPool: nullptr when this world has none yet. pool: made when missing,
        // which needs the default storage (the description makes a SparseSet).
        [[nodiscard]] IComponentPool* existingPool(const ComponentInfo& info) {
            return info.id < componentPools.size() ? componentPools[info.id].get() : nullptr;
        }

        IComponentPool& pool(const ComponentInfo& info) {
            static_assert(std::is_same_v<Pool<int>, SparseSet<int>>,
                          "pools made from a ComponentInfo are SparseSets; another storage needs its own makePool");
            if (info.id >= componentPools.size()) componentPools.resize(info.id + 1);
            if (!componentPools[info.id]) componentPools[info.id] = info.makePool();
            return *componentPools[info.id];
        }

    private:
        // throws if a view walks one of the entity's components; `what` names the change
        void requireNoneWalked(const Entity entity, const std::string_view what) const {
            for (const auto& pool : componentPools) {
                if (pool && pool->walked() && pool->has(entity)) {
                    throw std::logic_error("can't " + std::string(what) + " entity " + std::to_string(entity) +
                                           " while a view is walking its " + std::string(pool->componentName()) +
                                           " components; queue the removal (World::queueRemoval) instead");
                }
            }
        }

    public:
        // Throws, changing nothing, if a view is walking one of the entity's components:
        // a half-destroyed entity would be worse than either outcome.
        void removeAll(const Entity entity) {
            requireNoneWalked(entity, "destroy");
            for (const auto& pool : componentPools) {
                if (pool && pool->has(entity)) pool->remove(entity);
            }
        }

        // Every component of the entity, taken out of the pools whole (the entity is left
        // with none). Throws, taking nothing, if a view is walking one of them.
        [[nodiscard]] std::vector<std::unique_ptr<StoredComponent>> takeAll(const Entity entity) {
            requireNoneWalked(entity, "store");
            std::vector<std::unique_ptr<StoredComponent>> taken;
            for (const auto& pool : componentPools) {
                if (!pool) continue;
                if (auto component = pool->take(entity)) taken.push_back(std::move(component));
            }
            return taken;
        }

        // Puts components from takeAll back on the entity, replacing any of the same type it
        // has been given since; `stored` is left holding spent values. Throws, putting
        // nothing back, if a view is walking one of the pools they go into.
        void putBack(const Entity entity, std::vector<std::unique_ptr<StoredComponent>>& stored) {
            for (const auto& component : stored) {
                const auto& pool = componentPools.at(component->type());
                if (pool && pool->walked()) {
                    throw std::logic_error("can't restore entity " + std::to_string(entity) +
                                           " while a view is walking its " + std::string(pool->componentName()) +
                                           " components");
                }
            }
            for (const auto& component : stored) component->putBack(*componentPools[component->type()], entity);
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
