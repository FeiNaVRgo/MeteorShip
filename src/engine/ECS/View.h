#ifndef METEORSHIP_VIEW_H
#define METEORSHIP_VIEW_H

#include <array>
#include <cstddef>
#include <functional>
#include <vector>

#include "engine/ECS/Entity.h"
#include "engine/ECS/SparseSet.h"

namespace ms::engine::ecs {
    // Components an entity must not have to be in a view:
    //   ecs.view<Transform, Rigidbody>(ecs::exclude<Dormant>)
    template<typename... Ts>
    struct Exclude {};

    template<typename... Ts>
    inline constexpr Exclude<Ts...> exclude{};

    template<typename Store, typename Excluded, typename... Components>
    class BasicView;

    // Every entity that has all of Components and none of Excluded. Iterates the smallest
    // of the pools and skips entities missing one of the others.
    //   ecs.view<Transform, Rigidbody>().each([](Entity e, Transform& t, Rigidbody& b) { ... });
    //
    // While each() runs, the pools of Components are marked as walked: adding one of those
    // components to an entity that lacks it, removing one, or destroying an entity that
    // has one throws (see IComponentPool). Changing values, other components and excluded
    // ones is fine. Anything that may spawn or remove (Lua hooks, effects, shooting) runs
    // after the view, on entities collected in it.
    template<typename Store, typename... Excluded, typename... Components>
        requires(sizeof...(Components) > 0)
    class BasicView<Store, Exclude<Excluded...>, Components...> {
        using Entities = std::vector<Entity>;

        Store* store;
        const Entities* entities;

        [[nodiscard]] static const Entities& smallestPool(const Store& store) {
            const Entities* smallest = nullptr;
            ((smallest = !smallest || store.template entitiesWith<Components>().size() < smallest->size()
                             ? &store.template entitiesWith<Components>()
                             : smallest),
             ...);
            return *smallest;
        }

        [[nodiscard]] bool matches(const Entity entity) const {
            return (store->template has<Components>(entity) && ...) &&
                   !(store->template has<Excluded>(entity) || ...);
        }

    public:
        explicit BasicView(Store& store) : store(&store), entities(&smallestPool(store)) {}

        // func(entity, components&...) for every match
        template<typename Func>
            requires std::invocable<Func&, Entity, Components&...>
        void each(Func&& func) const {
            const WalkGuard<sizeof...(Components)> guard(
                std::array<IComponentPool*, sizeof...(Components)>{store->template existingPool<Components>()...});
            for (const Entity entity : *entities) {
                if (matches(entity)) std::invoke(func, entity, store->template get<Components>(entity)...);
            }
        }

        // how many entities have every one of the components
        [[nodiscard]] std::size_t count() const {
            std::size_t matching = 0;
            for (const Entity entity : *entities) matching += matches(entity) ? 1 : 0;
            return matching;
        }

        // the first match, or NullEntity
        [[nodiscard]] Entity front() const {
            for (const Entity entity : *entities) {
                if (matches(entity)) return entity;
            }
            return NullEntity;
        }
    };

    template<typename Store, typename... Components>
    using View = BasicView<Store, Exclude<>, Components...>;
}

#endif //METEORSHIP_VIEW_H
