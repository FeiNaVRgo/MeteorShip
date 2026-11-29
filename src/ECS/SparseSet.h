#ifndef METEORSHIP_SPARSESET_H
#define METEORSHIP_SPARSESET_H

// Component storage: one pool per component type. The ECS only needs what the
// ComponentPool concept lists, so another storage (chunked, paged...) can replace
// SparseSet by being passed to BasicComponentManager.

#include <cassert>
#include <concepts>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <typeinfo>
#include <utility>
#include <vector>

#include "ECS/Entity.h"

namespace ms::ecs {
    // the type-erased part every pool has, so an entity can be removed from all of them
    class IComponentPool {
    public:
        virtual ~IComponentPool() = default;
        virtual void remove(Entity entity) = 0;
        [[nodiscard]] virtual bool has(Entity entity) const = 0;
        [[nodiscard]] virtual std::size_t size() const = 0;
    };

    template<typename P, typename T>
    concept ComponentPool = std::derived_from<P, IComponentPool> && std::default_initializable<P> &&
        requires(P pool, const P constPool, Entity entity, T value) {
            { pool.emplace(entity, std::move(value)) } -> std::same_as<T&>;
            { pool.get(entity) } -> std::same_as<T&>;
            { pool.tryGet(entity) } -> std::same_as<T*>;
            { constPool.entities() } -> std::convertible_to<const std::vector<Entity>&>;
        };

    template<typename T>
    class SparseSet final : public IComponentPool {
        static constexpr Entity Empty = static_cast<Entity>(-1);

        // sparse is indexed by slot index; dense holds full handles, so a stale
        // handle (old version) is rejected by the dense[pos] == entity check
        std::vector<Entity> sparse;
        std::vector<Entity> dense;
        std::vector<T> components;

        [[nodiscard]] std::size_t slotOf(const Entity entity) const { return sparse[indexOf(entity)]; }

        [[noreturn]] static void throwMissing(const Entity entity) {
            throw std::out_of_range("entity " + std::to_string(entity) + " has no component " + typeid(T).name());
        }

    public:
        [[nodiscard]] bool has(const Entity entity) const override {
            const auto index = indexOf(entity);
            if (index >= sparse.size()) return false;
            const std::size_t pos = sparse[index];
            return pos != Empty && pos < dense.size() && dense[pos] == entity;
        }

        // Throws in every build when the component is missing; a Release build
        // would otherwise read some other entity's component (or past the end).
        template<typename Self>
        [[nodiscard]] auto& get(this Self& self, const Entity entity) {
            assert(self.has(entity));
            if (!self.has(entity)) throwMissing(entity);
            return self.components[self.slotOf(entity)];
        }

        // nullptr when the entity has no such component; one lookup instead of has + get
        template<typename Self>
        [[nodiscard]] auto* tryGet(this Self& self, const Entity entity) {
            return self.has(entity) ? &self.components[self.slotOf(entity)] : nullptr;
        }

        template<typename... Args>
        T& emplace(const Entity entity, Args&&... args) {
            if (has(entity)) {
                T& component = components[slotOf(entity)];
                component = T(std::forward<Args>(args)...);
                return component;
            }

            const auto index = indexOf(entity);
            if (index >= sparse.size()) sparse.resize(index + 1, Empty);
            // a component left behind by an older version of this slot is dropped
            if (sparse[index] != Empty) remove(dense[sparse[index]]);

            sparse[index] = static_cast<Entity>(dense.size());
            dense.push_back(entity);
            return components.emplace_back(std::forward<Args>(args)...);
        }

        void remove(const Entity entity) override {
            if (!has(entity)) return;
            const std::size_t pos = slotOf(entity);
            const std::size_t lastPos = dense.size() - 1;
            if (pos != lastPos) {
                const auto lastEntity = dense[lastPos];
                dense[pos] = lastEntity;
                components[pos] = std::move(components[lastPos]);
                sparse[indexOf(lastEntity)] = static_cast<Entity>(pos);
            }
            dense.pop_back();
            components.pop_back();
            sparse[indexOf(entity)] = Empty;
        }

        // every (entity, component) pair, in storage order
        template<typename Func>
        void each(Func&& func) {
            for (std::size_t i = 0; i < dense.size(); ++i) func(dense[i], components[i]);
        }

        [[nodiscard]] const std::vector<T>& view() const { return components; }
        [[nodiscard]] const std::vector<Entity>& entities() const { return dense; }
        [[nodiscard]] std::size_t size() const override { return dense.size(); }
        [[nodiscard]] bool empty() const { return dense.empty(); }

        void clear() {
            sparse.clear();
            dense.clear();
            components.clear();
        }
    };

    static_assert(ComponentPool<SparseSet<int>, int>);
}

#endif //METEORSHIP_SPARSESET_H
