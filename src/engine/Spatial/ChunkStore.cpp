#include "engine/Spatial/ChunkStore.h"

#include <boost/json/serialize.hpp>

namespace ms::engine::spatial {
    namespace {
        // what a recipe's data holds beyond the value itself, roughly (its text's length)
        std::size_t dataBytes(const boost::json::value& data) {
            return data.is_object() || data.is_array() || data.is_string() ? boost::json::serialize(data).size() : 0;
        }
    }

    void ChunkStore::count(const Entry& entry, const int sign) {
        const auto add = [sign](std::size_t& total, const std::size_t amount) {
            total = sign > 0 ? total + amount : total - amount;
        };
        if (const auto* recipe = std::get_if<EntityRecipe>(&entry)) {
            add(recipesKept, 1);
            add(bytes, sizeof(Entry) + recipe->kind.capacity() + recipe->id.capacity() + dataBytes(recipe->data));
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
        wholeCount = recipesKept = bytes = 0;
    }

    void ChunkStore::put(ecs::ECS& ecs, const ChunkCoord coord, std::string generator,
                         const std::span<const ecs::Entity> entities, const DescribeEntity& describe) {
        StoredChunk chunk{.generator = std::move(generator), .entries = {}};
        for (const auto entity : entities) {
            if (!ecs.isEntityAlive(entity)) continue;
            if (auto recipe = describe ? describe(ecs, entity) : std::nullopt) {
                ecs.destroyEntity(entity);
                chunk.entries.emplace_back(std::move(*recipe));
            } else {
                chunk.entries.emplace_back(ecs.storeEntity(entity));
            }
        }
        replace(coord, std::move(chunk));
    }

    std::optional<ChunkStore::Restored> ChunkStore::take(ecs::ECS& ecs, const ChunkCoord coord, const MakeEntity& make) {
        const auto found = stored.find(coord);
        if (found == stored.end()) return std::nullopt;
        Restored restored{.generator = std::move(found->second.generator), .entities = {}};
        auto entries = std::move(found->second.entries);
        stored.erase(found);

        std::size_t recipeIndex = 0;
        for (auto& entry : entries) {
            count(entry, -1);
            if (const auto* recipe = std::get_if<EntityRecipe>(&entry)) {
                const auto entity = make ? make(*recipe, coord, recipeIndex) : ecs::NullEntity;
                ++recipeIndex;
                if (ecs.isEntityAlive(entity)) restored.entities.push_back(entity);
                continue;
            }
            auto& whole = std::get<ecs::StoredEntity>(entry);
            const auto entity = whole.entity;
            // false when it was destroyed while put away
            if (ecs.restoreEntity(whole)) restored.entities.push_back(entity);
        }
        return restored;
    }

    void ChunkStore::exportTo(ecs::ECS& ecs, const DescribeEntity& describe, std::vector<ChunkRecord>& records,
                              std::size_t& skipped) {
        for (auto& [coord, chunk] : stored) {
            ChunkRecord record{.coord = coord, .generator = chunk.generator, .recipes = {}};
            for (auto& entry : chunk.entries) {
                if (const auto* recipe = std::get_if<EntityRecipe>(&entry)) {
                    record.recipes.push_back(*recipe);
                    continue;
                }
                // put back for a moment, described, and put away again as it was
                count(entry, -1);
                auto& whole = std::get<ecs::StoredEntity>(entry);
                const auto entity = whole.entity;
                if (!ecs.restoreEntity(whole)) {
                    whole.entity = ecs::NullEntity; // destroyed while put away: dropped below
                    continue;
                }
                if (auto recipe = describe ? describe(ecs, entity) : std::nullopt) {
                    record.recipes.push_back(std::move(*recipe));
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
            for (auto& recipe : record.recipes) chunk.entries.emplace_back(std::move(recipe));
            replace(record.coord, std::move(chunk));
        }
    }
}
