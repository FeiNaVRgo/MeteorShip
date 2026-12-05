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

#include "engine/ECS/ComponentManager.h"
#include "engine/ECS/Entity.h"
#include "engine/ECS/EntityManager.h"
#include "engine/ECS/System.h"
#include "engine/ECS/View.h"

namespace ms::engine::ecs {
    // An entity put away whole (BasicECS::storeEntity): its components, taken out of every
    // pool. The entity itself stays alive with no components, so no view or system sees
    // it and nothing walks it, while every handle to it (in a behavior tree, a Lua table,
    // a hook) stays valid for when its components are put back (restoreEntity).
    struct StoredEntity {
        Entity entity = NullEntity;
        std::vector<std::unique_ptr<StoredComponent>> components;

        // what its components take at least (their sizeof, not what they point to)
        [[nodiscard]] std::size_t bytes() const {
            std::size_t total = sizeof(StoredEntity);
            for (const auto& component : components) total += component->size() + sizeof(component);
            return total;
        }
    };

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

        // Puts the entity away whole (see StoredEntity): takes all its components, and
        // leaves it alive with none. Throws, taking nothing, while a view walks one of them.
        [[nodiscard]] StoredEntity storeEntity(const Entity entity) {
            if (!entityManager.isAlive(entity)) return {};
            return {.entity = entity, .components = componentManager.takeAll(entity)};
        }

        // Puts a stored entity's components back on it, replacing any it was given since.
        // False, dropping them, when the entity was destroyed in the meantime (its handle
        // is stale then, so this can't land on whatever reused the slot). Throws, putting
        // nothing back, while a view walks one of the pools they go into.
        bool restoreEntity(StoredEntity& stored) {
            if (!entityManager.isAlive(stored.entity)) {
                stored.components.clear();
                return false;
            }
            componentManager.putBack(stored.entity, stored.components);
            stored.components.clear();
            return true;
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
