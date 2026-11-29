//
// Created by iformat on 6/2/26.
//

#ifndef METEORSHIP_ECS_H
#define METEORSHIP_ECS_H
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <cassert>
#include <functional>
#include <iostream>
#include <stack>
#include <typeinfo>

namespace ms {
    class World;

    constexpr static inline uint8_t MAX_COMPONENTS = 32;

    namespace ecs {
        // An Entity is a handle: the low 20 bits are the slot index, the high 12 bits
        // the slot's version. Destroying an entity bumps its slot's version, so an old
        // handle never matches the entity that later reuses the slot.
        using Entity = uint32_t;
        using Version = uint32_t;
        using ComponentType = uint8_t;
        using Signature = std::bitset<MAX_COMPONENTS>;

        inline constexpr uint32_t EntityIndexBits = 20;
        inline constexpr uint32_t EntityVersionBits = 32 - EntityIndexBits;
        inline constexpr uint32_t EntityIndexMask = (1u << EntityIndexBits) - 1u;
        inline constexpr uint32_t EntityVersionMask = (1u << EntityVersionBits) - 1u;
        inline constexpr uint32_t MaxEntityIndex = EntityIndexMask;   // one past the last usable slot
        inline constexpr Version MaxEntityVersion = EntityVersionMask;

        // A handle that is never alive. Use it (or std::optional) for "no entity";
        // 0 is a real entity, normally the player.
        inline constexpr Entity NullEntity = 0xFFFFFFFFu;

        [[nodiscard]] constexpr uint32_t indexOf(const Entity entity) { return entity & EntityIndexMask; }
        [[nodiscard]] constexpr Version versionOf(const Entity entity) { return entity >> EntityIndexBits; }
        [[nodiscard]] constexpr Entity makeEntity(const uint32_t index, const Version version) {
            return (version << EntityIndexBits) | (index & EntityIndexMask);
        }

        inline ComponentType getNextComponentTypeId() {
            static ComponentType nextId = 0;
            return nextId++;
        }

        template<typename T>
        struct ComponentTypeId {
            static ComponentType get() {
                static const ComponentType id = getNextComponentTypeId();
                return id;
            }
        };

        class IComponentPool {
        public:
            virtual ~IComponentPool() = default;
            virtual void remove(Entity entity) = 0;
            [[nodiscard]] virtual bool has(Entity entity) const = 0;
            [[nodiscard]] virtual size_t size() const = 0;
        };

        template<typename T>
        class SparseSet : public IComponentPool {
        private:
            std::vector<Entity> sparse;
            std::vector<Entity> dense;
            std::vector<T> components;
        public:
            explicit SparseSet() = default;

            // sparse is indexed by slot index; dense holds full handles, so a stale
            // handle (old version) is rejected by the dense[pos] == entity check
            [[nodiscard]] bool has(Entity const entity) const override {
                const auto index = indexOf(entity);
                if (index >= sparse.size()) return false;
                const size_t pos = sparse[index];
                return pos != static_cast<Entity>(-1) && pos < dense.size() && dense[pos] == entity;
            }

            // Throws in every build when the component is missing; a Release build
            // would otherwise read some other entity's component (or past the end).
            T& get(Entity const entity) {
                assert(has(entity));
                if (!has(entity)) throwMissing(entity);
                return components[sparse[indexOf(entity)]];
            }

            [[nodiscard]] const T& get(Entity const entity) const {
                assert(has(entity));
                if (!has(entity)) throwMissing(entity);
                return components[sparse[indexOf(entity)]];
            }

            // nullptr when the entity has no such component; one lookup instead of has + get
            T* tryGet(Entity const entity) {
                return has(entity) ? &components[sparse[indexOf(entity)]] : nullptr;
            }

            [[noreturn]] static void throwMissing(Entity const entity) {
                throw std::out_of_range("entity " + std::to_string(entity) + " has no component " +
                                        typeid(T).name());
            }

            template<typename ...Args>
            T& emplace(Entity const entity, Args&& ...args) {
                if (has(entity)) {
                    T& comp = components[sparse[indexOf(entity)]];
                    comp = T(std::forward<Args>(args)...);
                    return comp;
                }

                const auto index = indexOf(entity);
                if (index >= sparse.size()) {
                    sparse.resize(index + 1, static_cast<Entity>(-1));
                }
                // a component left behind by an older version of this slot is dropped
                if (sparse[index] != static_cast<Entity>(-1)) {
                    remove(dense[sparse[index]]);
                }

                const size_t pos = dense.size();
                sparse[index] = static_cast<Entity>(pos);
                dense.push_back(entity);
                components.emplace_back(std::forward<Args>(args)...);
                return components.back();
            }

            void remove(Entity const entity) override {
                if (!has(entity)) return;
                const size_t pos = sparse[indexOf(entity)];
                const size_t lastPos = dense.size() - 1;
                const auto lastEntity = dense[lastPos];

                if (pos != lastPos) {
                    dense[pos] = lastEntity;
                    components[pos] = std::move(components[lastPos]);
                    sparse[indexOf(lastEntity)] = static_cast<Entity>(pos);
                }

                dense.pop_back();
                components.pop_back();
                sparse[indexOf(entity)] = static_cast<Entity>(-1);
            }

            T* raw_data() { return components.data(); }
            [[nodiscard]] const T* raw_data() const { return components.data(); }


            //probably useless function
            template<typename Func>
            void each(Func&& func) {
                for (size_t i = 0; i < dense.size(); ++i) {
                    func(dense[i], components[i]);
                }
            }

            [[nodiscard]] const std::vector<T>& view() const { return components; }
            [[nodiscard]] const std::vector<Entity>& entities() const { return dense; }

            [[nodiscard]] size_t size() const override { return dense.size(); }
            [[nodiscard]] bool empty() const { return dense.empty(); }

            void clear() {
                sparse.clear();
                dense.clear();
                components.clear();
            }
        };

        class ComponentManager {
        private:
            std::array<std::unique_ptr<IComponentPool>, MAX_COMPONENTS> componentPools{};
            // one past the highest type id that has a pool. Ids are handed out across all
            // worlds, so a world's pools can have gaps below this (L3)
            ComponentType poolEnd = 0;

            // Pools are made the first time a type is used, so every component type a
            // world has ever seen is cleaned up by destroyEntity. Nothing needs registering.
            template<typename T>
            SparseSet<T>& getPool() {
                const ComponentType id = ComponentTypeId<T>::get();
                if (id >= MAX_COMPONENTS) {
                    throw std::runtime_error(std::string("Too many component types (the limit is ") +
                                             std::to_string(MAX_COMPONENTS) + "); can't add " +
                                             typeid(T).name() + ". Raise MAX_COMPONENTS in ECS.h");
                }
                if (!componentPools[id]) {
                    componentPools[id] = std::make_unique<SparseSet<T>>();
                    poolEnd = std::max<ComponentType>(poolEnd, static_cast<ComponentType>(id + 1));
                }
                return *static_cast<SparseSet<T>*>(componentPools[id].get());
            }

            // a type this world has never used reads as an empty pool
            template<typename T>
            const SparseSet<T>& getPool() const {
                const ComponentType id = ComponentTypeId<T>::get();
                if (id >= MAX_COMPONENTS || !componentPools[id]) {
                    static const SparseSet<T> empty;
                    return empty;
                }
                return *static_cast<const SparseSet<T>*>(componentPools[id].get());
            }
        public:
            void removeComponentByType(const Entity entity, const ComponentType type) const {
                if (type >= poolEnd || !componentPools[type]) return;
                componentPools[type]->remove(entity);
            }

            void removeAllComponentsFromEntity(const Entity entity) const {
                for (ComponentType type = 0; type < poolEnd; ++type) {
                    if (componentPools[type] && componentPools[type]->has(entity)) {
                        componentPools[type]->remove(entity);
                    }
                }
            }

            // optional: makes the pool up front (it is made on first use anyway)
            template<typename T>
            void registerComponent() {
                (void)getPool<T>();
            }

            template<typename T, typename... Args>
            T& addComponent(Entity entity, Args&& ...args) {
                return getPool<T>().emplace(entity, std::forward<Args>(args)...);
            }

            template<typename T>
            bool hasComponent(Entity entity) {
                return getPool<T>().has(entity);
            }

            template<typename T>
            T& getComponent(Entity entity) {
                return getPool<T>().get(entity);
            }

            template<typename T>
            T* tryGetComponent(Entity entity) {
                return getPool<T>().tryGet(entity);
            }

            template<typename T>
            void removeComponent(Entity entity) {
                getPool<T>().remove(entity);
            }

            template<typename T, typename Func>
            void forEach(Func&& func) {
                getPool<T>().each(std::forward<Func>(func));
            }

            template<typename T>
            T* getComponentArray() {
                return getPool<T>().raw_data();
            }

            template<typename T>
            [[nodiscard]] std::vector<Entity> const& getEntitiesWithComponent() const {
                return getPool<T>().entities();
            }
        };

        class EntityManager {
        private:
            struct EntityData {
                Version version = 0;
                bool alive = false;
            };

            // one entry per slot; the vector never shrinks. Destroyed slots go on the
            // free list with their version already bumped, so old handles are invalid
            // while the slot waits to be reused.
            std::vector<EntityData> entities;
            std::stack<uint32_t> freeList;
            size_t aliveCount = 0;

        public:
            Entity create() {
                uint32_t index;
                if (!freeList.empty()) {
                    index = freeList.top();
                    freeList.pop();
                } else {
                    if (entities.size() >= MaxEntityIndex) {
                        throw std::runtime_error("Too many entities (limit is 2^20 slots)");
                    }
                    index = static_cast<uint32_t>(entities.size());
                    entities.emplace_back();
                }
                entities[index].alive = true;
                aliveCount++;
                return makeEntity(index, entities[index].version);
            }

            void destroy(const Entity entity) {
                if (!isAlive(entity)) return;
                auto& data = entities[indexOf(entity)];
                data.alive = false;
                aliveCount--;
                if (data.version >= MaxEntityVersion) {
                    // out of versions: retire the slot instead of wrapping around,
                    // which would let a very old handle match again
                    return;
                }
                data.version++;
                freeList.push(indexOf(entity));
            }

            [[nodiscard]] bool isAlive(const Entity entity) const {
                const auto index = indexOf(entity);
                return index < entities.size() && entities[index].alive &&
                       entities[index].version == versionOf(entity);
            }

            [[nodiscard]] Version getVersion(const Entity entity) const {
                return versionOf(entity);
            }

            // handles of every live entity, in slot order
            [[nodiscard]] std::vector<Entity> aliveEntities() const {
                std::vector<Entity> result;
                result.reserve(aliveCount);
                for (uint32_t index = 0; index < entities.size(); ++index) {
                    if (entities[index].alive) result.push_back(makeEntity(index, entities[index].version));
                }
                return result;
            }

            [[nodiscard]] size_t getAliveCount() const { return aliveCount; }
            [[nodiscard]] size_t capacity() const { return entities.size(); }
        };

        template<typename ...Components>
        class View {
        private:
            using Entities = std::vector<Entity>;

            ComponentManager* cm;
            Entities const& entities;

            template<typename T>
            [[nodiscard]] auto& getEntitiesFromType() const {
                return cm->getEntitiesWithComponent<T>();
            }

            template<typename First, typename Second, typename ...Rest>
            [[nodiscard]] auto& findPoolWithMinEntities() {
                auto& firstVal = getEntitiesFromType<First>();
                auto& secondVal = findPoolWithMinEntities<Second>();
                return firstVal.size() < secondVal.size() ? firstVal : secondVal;
            }

            template<typename T>
            [[nodiscard]] auto& findPoolWithMinEntities() const {
                return getEntitiesFromType<T>();
            }

        public:
            explicit View(ComponentManager* cm) : cm(cm), entities(findPoolWithMinEntities<Components...>()) {}

            class Iterator {
            private:
                Entities::const_iterator entityIt;
                Entities::const_iterator end;
                ComponentManager* cm;

                void skipMissing() {
                    while (entityIt != end && !hasAllComponents(*entityIt)) {
                        ++entityIt;
                    }
                }

                [[nodiscard]] bool hasAllComponents(const Entity entity) const {
                    return (cm->hasComponent<Components>(entity) && ...);
                }
            public:
                Iterator(ComponentManager* mgr,
                         const Entities::const_iterator it,
                         const Entities::const_iterator endIt)
                    : entityIt(it), end(endIt), cm(mgr) {
                    skipMissing();
                }

                Iterator& operator++() {
                    ++entityIt;
                    skipMissing();
                    return *this;
                }

                std::tuple<Components&...> operator*() {
                    return {cm->getComponent<Components>(*entityIt)...};
                }

                bool operator!=(const Iterator& other) const {
                    return entityIt != other.entityIt;
                }
            };

            Iterator begin() {
                return Iterator(cm, entities.begin(), entities.end());
            }

            Iterator end() {
                return Iterator(cm, entities.end(), entities.end());
            }

            template<typename Func>
            void each(Func&& func) {
                for (Entity entity : entities) {
                    if ((cm->hasComponent<Components>(entity) && ...)) {
                        func(entity, cm->getComponent<Components>(entity)...);
                    }
                }
            }
        };

        class ECS;

        class System {
        private:
            World* world = nullptr;

            friend class ECS;

        public:
            virtual ~System() = default;

            [[nodiscard]] World& getWorld() const {
                assert(world != nullptr);
                return *world;
            }

            virtual void update(float deltaTime) {}
            virtual void render() {}
            // drop any cached state (entity IDs, timers); called when the world is cleared
            virtual void reset() {}
        };

        class ECS {
        private:
            ComponentManager componentManager;
            EntityManager entityManager;
            std::vector<std::unique_ptr<System>> systems;
        public:

            template<typename T>
            void registerComponent() {
                componentManager.registerComponent<T>();
            }

            template<typename T, typename ... Args>
            T& addComponent(Entity entity, Args&& ...args) {
                assert(isEntityAlive(entity) && "addComponent on a dead or stale entity");
                if (!isEntityAlive(entity)) {
                    throw std::logic_error("addComponent called on a dead or stale entity");
                }
                T& component = componentManager.addComponent<T>(entity, std::forward<Args>(args)...);
                return component;
            }

            template<typename T>
            bool hasComponent(const Entity entity) {
                return isEntityAlive(entity) && componentManager.hasComponent<T>(entity);
            }

            template<typename T>
            T& getComponent(const Entity entity) {
                assert(isEntityAlive(entity) && "getComponent on a dead or stale entity");
                return componentManager.getComponent<T>(entity);
            }

            // nullptr if the entity is dead or lacks the component
            template<typename T>
            T* tryGetComponent(const Entity entity) {
                return isEntityAlive(entity) ? componentManager.tryGetComponent<T>(entity) : nullptr;
            }

            template<typename T>
            void removeComponent(const Entity entity) {
                if (hasComponent<T>(entity)) {
                    componentManager.removeComponent<T>(entity);
                }
            }

            Entity createEntity() {
                return entityManager.create();
            }

            void destroyEntity(const Entity entity) {
                if (!entityManager.isAlive(entity)) return;
                componentManager.removeAllComponentsFromEntity(entity);
                entityManager.destroy(entity);
            }

            [[nodiscard]] bool isEntityAlive(Entity entity) const {
                return entityManager.isAlive(entity);
            }

            [[nodiscard]] size_t getAliveCount() const { return entityManager.getAliveCount(); }

            // destroys every entity and resets every system's cached state
            void clear() {
                for (const auto entity : entityManager.aliveEntities()) {
                    destroyEntity(entity);
                }
                for (auto& system : systems) {
                    system->reset();
                }
            }

            template<typename ... Components>
            View<Components...> view() {
                return View<Components...>(&componentManager);
            }

            template<typename S, typename ...Args>
            S& registerSystem(World& world, Args&& ...args) {
                auto system = std::make_unique<S>(std::forward<Args>(args)...);
                system->world = &world;
                S& ref = *system;
                systems.emplace_back(std::move(system));
                return ref;
            }

            void update(float const deltaTime) const {
                for (auto& system : systems) {
                    system->update(deltaTime);
                }
            }

            void render() const {
                for (auto& system : systems) {
                    system->render();
                }
            }

            template<typename T, typename Func>
            void forEach(Func&& func) {
                componentManager.forEach<T>(std::forward<Func>(func));
            }
        };
    } // ecs
} // ms

#endif //METEORSHIP_ECS_H
