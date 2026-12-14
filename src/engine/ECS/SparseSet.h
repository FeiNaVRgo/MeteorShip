#ifndef METEORSHIP_SPARSESET_H
#define METEORSHIP_SPARSESET_H

// Component storage: one pool per component type. The ECS only needs what the
// ComponentPool concept lists, so another storage (chunked, paged...) can replace
// SparseSet by being passed to BasicComponentManager.

#include <array>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "engine/ECS/Entity.h"

namespace ms::engine::ecs {
    class IComponentPool;

    // One component taken out of its pool whole (IComponentPool::take), to be put back on
    // the same entity later. Lets an entity be put away and brought back exactly as it
    // was without any code per component type (see BasicECS::storeEntity).
    class StoredComponent {
    public:
        virtual ~StoredComponent() = default;
        // the type it was taken from; it goes back into that type's pool
        [[nodiscard]] virtual ComponentType type() const = 0;
        // sizeof the component: what it takes at least, not counting what it points to
        [[nodiscard]] virtual std::size_t size() const = 0;
        // Moves the value into `pool`, which must be the pool of type(), adding it to the
        // entity or replacing the one it has. Only once: the value is gone afterwards.
        virtual void putBack(IComponentPool& pool, Entity entity) = 0;
    };

    // The type-erased part every pool has, so an entity can be removed from all of them.
    //
    // A pool also counts the loops walking it (views, forEach). While one is, adding an
    // entity to the pool or removing one would move the entities and components out from
    // under it (a dangling iterator, a component reference to freed memory, an entity
    // visited twice), so a pool throws std::logic_error instead. Replacing a component an
    // entity already has is allowed: nothing moves. Inside a loop, collect the entities
    // and make the change after it, or queue the removal (World::queueRemoval).
    class IComponentPool {
        std::size_t walkers = 0;

    protected:
        // throws if a loop is walking this pool; `what` is "add" or "remove"
        void requireNotWalked(const std::string_view what, const Entity entity) const {
            if (walkers == 0) return;
            throw std::logic_error("can't " + std::string(what) + " " + std::string(componentName()) + " (entity " +
                                   std::to_string(entity) + ") while a view is walking those components; collect "
                                   "the entities in the view and change them after it");
        }

    public:
        virtual ~IComponentPool() = default;
        virtual void remove(Entity entity) = 0;
        // Removes the entity's component and hands it over whole; nullptr when it has none.
        // Throws like remove() while the pool is walked.
        [[nodiscard]] virtual std::unique_ptr<StoredComponent> take(Entity entity) = 0;
        [[nodiscard]] virtual bool has(Entity entity) const = 0;
        [[nodiscard]] virtual std::size_t size() const = 0;
        // The same without the component type, for code that only has a ComponentInfo
        // (engine/ECS/ComponentInfo.h), like the Lua bindings. rawGet: nullptr when the
        // entity has none. rawAdd: the entity's component, made with its default
        // constructor first if it has none (throws when it has no default constructor,
        // or like an add while the pool is walked).
        [[nodiscard]] virtual void* rawGet(Entity entity) = 0;
        virtual void* rawAdd(Entity entity) = 0;
        [[nodiscard]] virtual const std::vector<Entity>& entityList() const = 0;
        // the component type, for error messages
        [[nodiscard]] virtual std::string_view componentName() const = 0;

        void beginWalk() { ++walkers; }
        void endWalk() {
            assert(walkers > 0);
            --walkers;
        }
        [[nodiscard]] bool walked() const { return walkers > 0; }
    };

    // Marks pools as walked for as long as it lives (null entries are skipped: a type
    // the world has no pool for yet has nothing to walk).
    template<std::size_t N>
    class WalkGuard {
        std::array<IComponentPool*, N> pools;

    public:
        explicit WalkGuard(const std::array<IComponentPool*, N>& walked) : pools(walked) {
            for (auto* pool : pools) {
                if (pool) pool->beginWalk();
            }
        }
        ~WalkGuard() {
            for (auto* pool : pools) {
                if (pool) pool->endWalk();
            }
        }
        WalkGuard(const WalkGuard&) = delete;
        WalkGuard& operator=(const WalkGuard&) = delete;
    };

    // emplace and remove must call requireNotWalked (see IComponentPool)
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
            throw std::out_of_range("entity " + std::to_string(entity) + " has no component " +
                                    std::string(componentTypeName<T>()));
        }

        class Stored final : public StoredComponent {
            T value;

        public:
            explicit Stored(T&& value) : value(std::move(value)) {}
            [[nodiscard]] ComponentType type() const override { return componentTypeId<T>(); }
            [[nodiscard]] std::size_t size() const override { return sizeof(T); }
            void putBack(IComponentPool& pool, const Entity entity) override {
                static_cast<SparseSet&>(pool).emplace(entity, std::move(value));
            }
        };

    public:
        [[nodiscard]] bool has(const Entity entity) const override {
            const auto index = indexOf(entity);
            if (index >= sparse.size()) return false;
            const std::size_t pos = sparse[index];
            return pos != Empty && pos < dense.size() && dense[pos] == entity;
        }

        [[nodiscard]] std::string_view componentName() const override { return componentTypeName<T>(); }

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

        // Adds the component, or replaces the one the entity already has.
        template<typename... Args>
        T& emplace(const Entity entity, Args&&... args) {
            if (has(entity)) {
                T& component = components[slotOf(entity)];
                component = T(std::forward<Args>(args)...);
                return component;
            }
            requireNotWalked("add", entity);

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
            requireNotWalked("remove", entity);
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

        [[nodiscard]] void* rawGet(const Entity entity) override { return tryGet(entity); }

        void* rawAdd(const Entity entity) override {
            if (T* existing = tryGet(entity)) return existing;
            if constexpr (std::is_default_constructible_v<T>) {
                return &emplace(entity);
            } else {
                throw std::logic_error("can't add " + std::string(componentTypeName<T>()) +
                                       " without values: it has no default constructor");
            }
        }

        [[nodiscard]] const std::vector<Entity>& entityList() const override { return dense; }

        [[nodiscard]] std::unique_ptr<StoredComponent> take(const Entity entity) override {
            if (!has(entity)) return nullptr;
            requireNotWalked("remove", entity);
            auto stored = std::make_unique<Stored>(std::move(components[slotOf(entity)]));
            remove(entity);
            return stored;
        }

        // every (entity, component) pair, in storage order
        template<typename Func>
        void each(Func&& func) {
            const WalkGuard<1> guard({this});
            for (std::size_t i = 0; i < dense.size(); ++i) func(dense[i], components[i]);
        }

        [[nodiscard]] const std::vector<T>& view() const { return components; }
        [[nodiscard]] const std::vector<Entity>& entities() const { return dense; }
        [[nodiscard]] std::size_t size() const override { return dense.size(); }
        [[nodiscard]] bool empty() const { return dense.empty(); }

        void clear() {
            requireNotWalked("remove", NullEntity);
            sparse.clear();
            dense.clear();
            components.clear();
        }
    };

    static_assert(ComponentPool<SparseSet<int>, int>);
}

#endif //METEORSHIP_SPARSESET_H
