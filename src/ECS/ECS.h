#ifndef METEORSHIP_ECS_H
#define METEORSHIP_ECS_H

// The entity-component-system facade. Storage and entity bookkeeping are template
// parameters (see ComponentPool and EntityAllocator), so either can be replaced
// without touching the systems:  using MyECS = ecs::BasicECS<BasicComponentManager<MyPool>>;

#include <cassert>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include "ECS/ComponentManager.h"
#include "ECS/Entity.h"
#include "ECS/EntityManager.h"
#include "ECS/System.h"
#include "ECS/View.h"

namespace ms::ecs {
    template<typename Components = ComponentManager, typename Entities = EntityManager>
    class BasicECS {
        static_assert(EntityAllocator<Entities>, "BasicECS: Entities must satisfy ecs::EntityAllocator");

        Components componentManager;
        Entities entityManager;
        std::vector<std::unique_ptr<System>> systems;

    public:
        template<typename T>
        void registerComponent() { componentManager.template registerComponent<T>(); }

        // Adds T, or replaces the T the entity already has. Throws std::logic_error when the
        // entity lacks T and a view is walking T's pool (see View.h).
        template<typename T, typename... Args>
        T& addComponent(const Entity entity, Args&&... args) {
            assert(isEntityAlive(entity) && "addComponent on a dead or stale entity");
            if (!isEntityAlive(entity)) throw std::logic_error("addComponent called on a dead or stale entity");
            return componentManager.template add<T>(entity, std::forward<Args>(args)...);
        }

        template<typename T>
        [[nodiscard]] bool hasComponent(const Entity entity) const {
            return isEntityAlive(entity) && componentManager.template has<T>(entity);
        }

        template<typename T>
        T& getComponent(const Entity entity) {
            assert(isEntityAlive(entity) && "getComponent on a dead or stale entity");
            return componentManager.template get<T>(entity);
        }

        // nullptr if the entity is dead or lacks the component
        template<typename T>
        T* tryGetComponent(const Entity entity) {
            return isEntityAlive(entity) ? componentManager.template tryGet<T>(entity) : nullptr;
        }

        template<typename T>
        void removeComponent(const Entity entity) {
            if (hasComponent<T>(entity)) componentManager.template remove<T>(entity);
        }

        Entity createEntity() { return entityManager.create(); }

        // Right away. Throws, destroying nothing, while a view walks one of the entity's
        // components; inside a system, World::queueRemoval is usually what you want.
        void destroyEntity(const Entity entity) {
            if (!entityManager.isAlive(entity)) return;
            componentManager.removeAll(entity);
            entityManager.destroy(entity);
        }

        [[nodiscard]] bool isEntityAlive(const Entity entity) const { return entityManager.isAlive(entity); }
        [[nodiscard]] std::size_t getAliveCount() const { return entityManager.getAliveCount(); }

        // destroys every entity and resets every system's cached state
        void clear() {
            for (const auto entity : entityManager.aliveEntities()) destroyEntity(entity);
            for (auto& system : systems) system->reset();
        }

        template<typename... Cs>
        [[nodiscard]] View<Components, Cs...> view() { return View<Components, Cs...>(componentManager); }

        // the entities with all of Cs and none of Ex: view<Transform>(ecs::exclude<Dormant>)
        template<typename... Cs, typename... Ex>
        [[nodiscard]] BasicView<Components, Exclude<Ex...>, Cs...> view(Exclude<Ex...>) {
            return BasicView<Components, Exclude<Ex...>, Cs...>(componentManager);
        }

        template<typename... Cs>
        [[nodiscard]] std::size_t count() { return view<Cs...>().count(); }

        // the first entity with all of Cs, or NullEntity
        template<typename... Cs>
        [[nodiscard]] Entity first() { return view<Cs...>().front(); }

        // func(entity, component&) for every entity with T; T's pool is walked meanwhile
        template<typename T, typename Func>
        void forEach(Func&& func) {
            componentManager.template pool<T>().each(std::forward<Func>(func));
        }

        template<typename S, typename... Args>
            requires std::derived_from<S, System>
        S& registerSystem(World& world, Args&&... args) {
            auto system = std::make_unique<S>(std::forward<Args>(args)...);
            system->world = &world;
            S& ref = *system;
            systems.push_back(std::move(system));
            return ref;
        }

        void update(const float deltaTime) const {
            for (const auto& system : systems) system->update(deltaTime);
        }

        void render() const {
            for (const auto& system : systems) system->render();
        }
    };

    using ECS = BasicECS<>;
}

#endif //METEORSHIP_ECS_H
