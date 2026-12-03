#ifndef METEORSHIP_VIEW_H
#define METEORSHIP_VIEW_H

#include <cstddef>
#include <functional>
#include <iterator>
#include <tuple>
#include <vector>

#include "ECS/Entity.h"

namespace ms::ecs {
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
    //   for (auto [transform, body] : ecs.view<Transform, Rigidbody>()) ...
    //   ecs.view<Transform, Rigidbody>().each([](Entity e, Transform& t, Rigidbody& b) { ... });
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

        class Iterator {
            const BasicView* view = nullptr;
            Entities::const_iterator current;

            void skipMissing() {
                while (current != view->entities->end() && !view->matches(*current)) ++current;
            }

        public:
            using value_type = std::tuple<Components&...>;
            using difference_type = std::ptrdiff_t;

            Iterator() = default;
            Iterator(const BasicView& view, const Entities::const_iterator at) : view(&view), current(at) { skipMissing(); }

            Iterator& operator++() {
                ++current;
                skipMissing();
                return *this;
            }
            Iterator operator++(int) {
                auto previous = *this;
                ++*this;
                return previous;
            }

            value_type operator*() const { return {view->store->template get<Components>(*current)...}; }
            [[nodiscard]] Entity entity() const { return *current; }

            bool operator==(const Iterator& other) const { return current == other.current; }
        };

        [[nodiscard]] Iterator begin() const { return {*this, entities->begin()}; }
        [[nodiscard]] Iterator end() const { return {*this, entities->end()}; }

        // func(entity, components&...) for every match
        template<typename Func>
            requires std::invocable<Func&, Entity, Components&...>
        void each(Func&& func) const {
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
