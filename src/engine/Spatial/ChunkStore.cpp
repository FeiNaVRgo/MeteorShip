#include "engine/Spatial/ChunkStore.h"

#include <boost/json/serialize.hpp>

namespace ms::engine::spatial {
    namespace {
        // whether it can be made again: it has a Recipe and isn't on its way out
        bool canSave(ecs::ECS& ecs, const ecs::Entity entity, const LeavingEntity& leaving) {
            return ecs.hasComponent<ecs::Recipe>(entity) && !(leaving && leaving(ecs, entity));
        }
    }

    void ChunkStore::count(const Entry& entry, const int sign) {
        const auto add = [sign](std::size_t& total, const std::size_t amount) {
            total = sign > 0 ? total + amount : total - amount;
        };
        if (const auto* saved = std::get_if<saves::SavedEntity>(&entry)) {
            add(savedCount, 1);
            add(bytes, sizeof(Entry) + saved->recipe.kind.capacity() + saved->recipe.id.capacity() +
                           boost::json::serialize(saved->components).size());
        } else {
            add(wholeCount, 1);
            add(bytes, std::get<ecs::StoredEntity>(entry).bytes());
        }
    }

    void ChunkStore::replace(const ChunkCoord coord, StoredChunk chunk) {
        if (const auto old = stored.find(coord); old != stored.end()) {
            for (const auto& entry : old->second.entries) count(entry, -1);
        }
        for (const auto& entry : chunk.entries) count(entry, +1);
        stored.insert_or_assign(coord, std::move(chunk));
    }

    void ChunkStore::clear() {
        stored.clear();
        wholeCount = savedCount = bytes = 0;
    }

    void ChunkStore::put(ecs::ECS& ecs, const ChunkCoord coord, std::string generator,
                         const std::span<const ecs::Entity> entities, const LeavingEntity& leaving) {
        StoredChunk chunk{.generator = std::move(generator), .entries = {}};
        for (const auto entity : entities) {
            if (!ecs.isEntityAlive(entity)) continue;
            const auto* recipe = ecs.tryGetComponent<ecs::Recipe>(entity);
            if (recipe && !recipe->keepWhole && canSave(ecs, entity, leaving)) {
                if (auto saved = saves::saveEntity(ecs, entity)) {
                    ecs.destroyEntity(entity);
                    chunk.entries.emplace_back(std::move(*saved));
                    continue;
                }
            }
            chunk.entries.emplace_back(ecs.storeEntity(entity));
        }
        replace(coord, std::move(chunk));
    }

    std::optional<ChunkStore::Restored> ChunkStore::take(ecs::ECS& ecs, const ChunkCoord coord, const MakeEntity& make) {
        const auto found = stored.find(coord);
        if (found == stored.end()) return std::nullopt;
        Restored restored{.generator = std::move(found->second.generator), .entities = {}};
        auto entries = std::move(found->second.entries);
        stored.erase(found);

        std::size_t savedIndex = 0;
        for (auto& entry : entries) {
            count(entry, -1);
            if (const auto* saved = std::get_if<saves::SavedEntity>(&entry)) {
                const auto entity = make ? make(*saved, coord, savedIndex) : ecs::NullEntity;
                ++savedIndex;
                if (ecs.isEntityAlive(entity)) restored.entities.push_back(entity);
                continue;
            }
            auto& whole = std::get<ecs::StoredEntity>(entry);
            const auto entity = whole.entity;
            // false when it was destroyed while stored
            if (ecs.restoreEntity(whole)) restored.entities.push_back(entity);
        }
        return restored;
    }

    void ChunkStore::exportTo(ecs::ECS& ecs, const LeavingEntity& leaving, std::vector<ChunkRecord>& records,
                              std::size_t& skipped) {
        for (auto& [coord, chunk] : stored) {
            ChunkRecord record{.coord = coord, .generator = chunk.generator, .entities = {}};
            for (auto& entry : chunk.entries) {
                if (const auto* saved = std::get_if<saves::SavedEntity>(&entry)) {
                    record.entities.push_back(*saved);
                    continue;
                }
                // restored for a moment, saved, and stored again as it was
                count(entry, -1);
                auto& whole = std::get<ecs::StoredEntity>(entry);
                const auto entity = whole.entity;
                if (!ecs.restoreEntity(whole)) {
                    whole.entity = ecs::NullEntity; // destroyed while stored: dropped below
                    continue;
                }
                auto saved = canSave(ecs, entity, leaving) ? saves::saveEntity(ecs, entity) : std::nullopt;
                if (saved) {
                    record.entities.push_back(std::move(*saved));
                } else {
                    ++skipped;
                }
                whole = ecs.storeEntity(entity);
                count(entry, +1);
            }
            std::erase_if(chunk.entries, [](const Entry& entry) {
                const auto* whole = std::get_if<ecs::StoredEntity>(&entry);
                return whole && whole->entity == ecs::NullEntity;
            });
            records.push_back(std::move(record));
        }
    }

    void ChunkStore::importFrom(std::vector<ChunkRecord> records) {
        for (auto& record : records) {
            StoredChunk chunk{.generator = std::move(record.generator), .entries = {}};
            for (auto& entity : record.entities) chunk.entries.emplace_back(std::move(entity));
            replace(record.coord, std::move(chunk));
        }
    }
}
