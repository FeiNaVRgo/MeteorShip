#ifndef METEORSHIP_ENTITYMANAGER_H
#define METEORSHIP_ENTITYMANAGER_H

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "engine/ECS/Entity.h"

namespace ms::engine::ecs {
    // what the ECS needs from whatever hands out entity handles
    template<typename M>
    concept EntityAllocator = std::default_initializable<M> &&
        requires(M manager, const M constManager, Entity entity) {
            { manager.create() } -> std::same_as<Entity>;
            manager.destroy(entity);
            { constManager.isAlive(entity) } -> std::convertible_to<bool>;
            { constManager.aliveEntities() } -> std::convertible_to<std::vector<Entity>>;
            { constManager.getAliveCount() } -> std::convertible_to<std::size_t>;
        };

    class EntityManager {
        struct EntityData {
            Version version = 0;
            bool alive = false;
        };

        // one entry per slot; the vector never shrinks. Destroyed slots go on the
        // free list with their version already bumped, so old handles are invalid
        // while the slot waits to be reused.
        std::vector<EntityData> entities;
        std::vector<std::uint32_t> freeList;
        std::size_t aliveCount = 0;

    public:
        Entity create() {
            std::uint32_t index;
            if (!freeList.empty()) {
                index = freeList.back();
                freeList.pop_back();
            } else {
                if (entities.size() >= MaxEntityIndex) throw std::runtime_error("Too many entities (limit is 2^20 slots)");
                index = static_cast<std::uint32_t>(entities.size());
                entities.emplace_back();
            }
            entities[index].alive = true;
            ++aliveCount;
            return makeEntity(index, entities[index].version);
        }

        void destroy(const Entity entity) {
            if (!isAlive(entity)) return;
            auto& data = entities[indexOf(entity)];
            data.alive = false;
            --aliveCount;
            // out of versions: retire the slot instead of wrapping around, which
            // would let a very old handle match again
            if (data.version >= MaxEntityVersion) return;
            ++data.version;
            freeList.push_back(indexOf(entity));
        }

        [[nodiscard]] bool isAlive(const Entity entity) const {
            const auto index = indexOf(entity);
            return index < entities.size() && entities[index].alive && entities[index].version == versionOf(entity);
        }

        // handles of every live entity, in slot order
        [[nodiscard]] std::vector<Entity> aliveEntities() const {
            std::vector<Entity> result;
            result.reserve(aliveCount);
            for (std::uint32_t index = 0; index < entities.size(); ++index) {
                if (entities[index].alive) result.push_back(makeEntity(index, entities[index].version));
            }
            return result;
        }

        [[nodiscard]] std::size_t getAliveCount() const { return aliveCount; }
        [[nodiscard]] std::size_t capacity() const { return entities.size(); }
    };

    static_assert(EntityAllocator<EntityManager>);
}

#endif //METEORSHIP_ENTITYMANAGER_H
