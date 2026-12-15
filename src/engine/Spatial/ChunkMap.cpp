#include "engine/Spatial/ChunkMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>

#include <boost/json/serialize.hpp>

#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/Transform.h"

namespace ms::engine::spatial {
    namespace {
        // splitmix64's finaliser: spreads every input bit over the whole result
        std::uint64_t mix(std::uint64_t value) {
            value += 0x9e3779b97f4a7c15ULL;
            value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
            value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
            return value ^ (value >> 31);
        }

        // clears `generating` however generate() ends
        struct GeneratingScope {
            std::optional<ChunkCoord>& generating;
            GeneratingScope(std::optional<ChunkCoord>& generating, const ChunkCoord chunk) : generating(generating) {
                generating = chunk;
            }
            ~GeneratingScope() { generating.reset(); }
        };

        // the entity, if it is alive and in the keeping of `coord`
        ChunkMember* memberOf(ecs::ECS& ecs, const ecs::Entity entity, const ChunkCoord coord) {
            auto* member = ecs.tryGetComponent<ChunkMember>(entity);
            return member && member->home == coord ? member : nullptr;
        }

        // what a recipe's data holds beyond the value itself, roughly (its text's length)
        std::size_t dataBytes(const boost::json::value& data) {
            return data.is_object() || data.is_array() || data.is_string() ? boost::json::serialize(data).size() : 0;
        }

        std::size_t recipeBytes(const EntityRecipe& recipe) {
            return sizeof(ChunkSave::Entry) + recipe.kind.capacity() + recipe.id.capacity() + dataBytes(recipe.data);
        }

        // frozen unless its chunk is active
        void matchState(ecs::ECS& ecs, const ecs::Entity entity, const ChunkState state) {
            if (state == ChunkState::Active) {
                ecs.removeComponent<Dormant>(entity);
            } else if (!ecs.hasComponent<Dormant>(entity)) {
                ecs.addComponent<Dormant>(entity);
            }
        }
    }

    std::string_view nameOf(const ChunkState state) {
        switch (state) {
            case ChunkState::Queued: return "queued";
            case ChunkState::Loaded: return "loaded";
            case ChunkState::Active: return "active";
        }
        return "?";
    }

    void ChunkMap::reset(const std::uint64_t seed, const ChunkCoord start) {
        chunks.clear();
        saves.clear();
        storedEntities = storedRecipes = storedBytes = 0;
        runSeed = seed;
        origin = start;
        view = active = load = keep = activeArea = {};
        groups.clear();
        groupIndex.clear();
        generating.reset();
    }

    std::vector<ChunkRecord> ChunkMap::exportChunks(ecs::ECS& ecs, const Describe& describe, std::size_t* skipped) {
        std::vector<ChunkRecord> records;
        std::size_t left = 0;
        const auto add = [&](ChunkRecord& record, const ecs::Entity entity) {
            if (auto recipe = describe ? describe(ecs, entity) : std::nullopt) {
                record.recipes.push_back(std::move(*recipe));
            } else {
                ++left;
            }
        };
        for (const auto& [coord, chunk] : chunks) {
            // not filled yet: it is generated (or restored from its save, below) as usual
            if (chunk.state == ChunkState::Queued) continue;
            ChunkRecord record{.coord = coord, .generator = chunk.generator};
            for (const auto entity : chunk.members) {
                if (memberOf(ecs, entity, coord)) add(record, entity);
            }
            records.push_back(std::move(record));
        }
        for (auto& [coord, saved] : saves) {
            ChunkRecord record{.coord = coord, .generator = saved.generator};
            for (auto& entry : saved.entities) {
                if (const auto* recipe = std::get_if<EntityRecipe>(&entry)) {
                    record.recipes.push_back(*recipe);
                    continue;
                }
                // put back for a moment, described, and put away again as it was
                auto& stored = std::get<ecs::StoredEntity>(entry);
                const auto entity = stored.entity;
                if (!ecs.restoreEntity(stored)) continue; // destroyed while put away: nothing to keep
                add(record, entity);
                stored = ecs.storeEntity(entity);
            }
            records.push_back(std::move(record));
        }
        if (skipped) *skipped = left;
        return records;
    }

    void ChunkMap::importChunks(const std::uint64_t seed, const ChunkCoord start, std::vector<ChunkRecord> records) {
        reset(seed, start);
        for (auto& record : records) {
            ChunkSave saved{.generator = std::move(record.generator)};
            for (auto& recipe : record.recipes) {
                ++storedRecipes;
                storedBytes += recipeBytes(recipe);
                saved.entities.emplace_back(std::move(recipe));
            }
            // even with nothing in it: the save keeps the chunk from being generated again
            saves.insert_or_assign(record.coord, std::move(saved));
        }
    }

    std::uint64_t ChunkMap::seedOf(const ChunkCoord chunk) const {
        const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.x));
        const auto y = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.y));
        return mix(runSeed ^ mix(x << 32 | y));
    }

    int ChunkMap::distanceFromOrigin(const ChunkCoord chunk) const {
        return std::max(std::abs(chunk.x - origin.x), std::abs(chunk.y - origin.y));
    }

    void ChunkMap::update(ecs::ECS& ecs, const ChunkRange& viewRange, const Generate& generate,
                          const std::optional<std::size_t> budgetGiven) {
        const std::size_t budget = budgetGiven.value_or(generationsPerStep);
        view = viewRange;
        active = viewRange.grown(rings.active);
        load = viewRange.grown(std::max(rings.load, rings.active));
        keep = viewRange.grown(std::max({rings.unload, rings.load, rings.active}));

        // out past the unload ring: saved and gone; still queued but out of the load ring:
        // no longer wanted (and nothing to save)
        for (auto it = chunks.begin(); it != chunks.end();) {
            const auto& [coord, chunk] = *it;
            const bool wanted = chunk.state == ChunkState::Queued ? inRing(coord, load) : inRing(coord, keep);
            if (wanted) {
                ++it;
                continue;
            }
            if (chunk.state != ChunkState::Queued) save(ecs, coord, chunk);
            it = chunks.erase(it);
        }

        // the groups reaching into the load ring come in whole; the active area takes in
        // the ones reaching into the active ring
        touched.clear();
        activeArea = active;
        load.forEach([this](const ChunkCoord coord) {
            const auto found = groupIndex.find(coord);
            if (found == groupIndex.end() || std::ranges::contains(touched, found->second)) return;
            touched.push_back(found->second);
            if (groups[found->second].overlaps(active)) activeArea = activeArea.merged(groups[found->second]);
        });
        queued.clear();
        const auto queue = [this](const ChunkCoord coord) {
            if (chunks.try_emplace(coord).first->second.state == ChunkState::Queued) queued.push_back(coord);
        };
        load.forEach(queue);
        for (const auto group : touched) {
            groups[group].forEach([&](const ChunkCoord coord) {
                if (!load.contains(coord)) queue(coord);
            });
        }

        // Nearest to the middle of the view first. A group's chunks all count as near as
        // its nearest one and come one after another (before plain chunks as near), so a
        // group is filled together; ties are broken by position, so the order is the same
        // every time.
        const float middleX = static_cast<float>(view.min.x + view.max.x) / 2.f;
        const float middleY = static_cast<float>(view.min.y + view.max.y) / 2.f;
        const auto distance = [&](const ChunkCoord coord) {
            const float dx = static_cast<float>(coord.x) - middleX;
            const float dy = static_cast<float>(coord.y) - middleY;
            return dx * dx + dy * dy;
        };
        std::ranges::sort(queued, {}, [&](const ChunkCoord coord) {
            const auto found = groupIndex.find(coord);
            if (found == groupIndex.end()) {
                return std::tuple(distance(coord), std::uint32_t{1}, std::uint32_t{0}, distance(coord), coord.y, coord.x);
            }
            const auto& group = groups[found->second];
            const ChunkCoord nearest{std::clamp(static_cast<int>(std::lround(middleX)), group.min.x, group.max.x),
                                     std::clamp(static_cast<int>(std::lround(middleY)), group.min.y, group.max.y)};
            return std::tuple(distance(nearest), std::uint32_t{0}, found->second, distance(coord), coord.y, coord.x);
        });
        std::size_t ahead = 0;
        for (const auto coord : queued) {
            const bool inActive = inRing(coord, active);
            // a chunk the player is about to reach can't wait for its turn
            if (!inActive && ahead >= budget) continue;
            if (!inActive) ++ahead;
            auto& chunk = chunks.at(coord);
            chunk.state = inActive ? ChunkState::Active : ChunkState::Loaded;
            if (const auto saved = saves.find(coord); saved != saves.end()) {
                restore(ecs, coord, chunk, saved->second);
                saves.erase(saved);
                continue;
            }
            const GeneratingScope scope(generating, coord);
            if (generate) generate(coord, chunk);
        }

        for (auto& [coord, chunk] : chunks) {
            if (chunk.state == ChunkState::Queued) continue;
            const auto wanted = inRing(coord, active) ? ChunkState::Active : ChunkState::Loaded;
            if (chunk.state != wanted) setState(ecs, coord, chunk, wanted);
        }
        moveMembers(ecs);
    }

    bool ChunkMap::inRing(const ChunkCoord chunk, const ChunkRange& ring) const {
        if (ring.contains(chunk)) return true;
        const auto found = groupIndex.find(chunk);
        return found != groupIndex.end() && groups[found->second].overlaps(ring);
    }

    bool ChunkMap::addGroup(const ChunkRange& range) {
        if (range.empty() || range.width() > maxGroupSide || range.height() > maxGroupSide) return false;
        bool free = true;
        range.forEach([&](const ChunkCoord chunk) { free = free && !groupIndex.contains(chunk); });
        if (!free) return false;
        const auto index = static_cast<std::uint32_t>(groups.size());
        groups.push_back(range);
        range.forEach([&](const ChunkCoord chunk) { groupIndex.emplace(chunk, index); });
        return true;
    }

    std::optional<ChunkRange> ChunkMap::groupOf(const ChunkCoord chunk) const {
        const auto found = groupIndex.find(chunk);
        return found == groupIndex.end() ? std::nullopt : std::optional(groups[found->second]);
    }

    void ChunkMap::setState(ecs::ECS& ecs, const ChunkCoord coord, Chunk& chunk, const ChunkState state) const {
        for (const auto entity : chunk.members) {
            if (memberOf(ecs, entity, coord)) matchState(ecs, entity, state);
        }
        chunk.state = state;
    }

    void ChunkMap::moveMembers(ecs::ECS& ecs) {
        moves.clear();
        for (auto& [coord, chunk] : chunks) {
            // only what is awake moves
            if (chunk.state != ChunkState::Active) continue;
            std::erase_if(chunk.members, [&](const ecs::Entity entity) {
                auto* member = memberOf(ecs, entity, coord);
                if (!member) return true; // gone, or in another chunk's keeping
                const auto* transform = ecs.tryGetComponent<ecs::Transform>(entity);
                if (!transform) return false;
                const auto there = grid.coordOf(transform->getPosition());
                if (there == coord) return false;
                // it stays this chunk's until the one it is in has been filled
                const auto found = chunks.find(there);
                if (found == chunks.end() || found->second.state == ChunkState::Queued) return false;
                member->home = there;
                moves.push_back({entity, there});
                return true;
            });
        }
        for (const auto& [entity, to] : moves) {
            auto& chunk = chunks.at(to);
            chunk.members.push_back(entity);
            matchState(ecs, entity, chunk.state);
        }
    }

    void ChunkMap::save(ecs::ECS& ecs, const ChunkCoord coord, const Chunk& chunk) {
        ChunkSave saved{.generator = chunk.generator};
        for (const auto entity : chunk.members) {
            if (!memberOf(ecs, entity, coord)) continue;
            if (auto recipe = recipes.describe ? recipes.describe(ecs, entity) : std::nullopt) {
                // made again from the recipe when the chunk loads
                ecs.destroyEntity(entity);
                ++storedRecipes;
                storedBytes += recipeBytes(*recipe);
                saved.entities.emplace_back(std::move(*recipe));
                continue;
            }
            auto stored = ecs.storeEntity(entity);
            ++storedEntities;
            storedBytes += stored.bytes();
            saved.entities.push_back(std::move(stored));
        }
        // even with nothing in it: the save is what keeps the chunk from being generated again
        saves.insert_or_assign(coord, std::move(saved));
    }

    void ChunkMap::restore(ecs::ECS& ecs, const ChunkCoord coord, Chunk& chunk, ChunkSave& saved) {
        chunk.generator = std::move(saved.generator);
        std::size_t recipeIndex = 0;
        for (auto& entry : saved.entities) {
            ecs::Entity entity = ecs::NullEntity;
            if (auto* recipe = std::get_if<EntityRecipe>(&entry)) {
                --storedRecipes;
                storedBytes -= recipeBytes(*recipe);
                if (recipes.make) entity = recipes.make(*recipe, coord, recipeIndex++);
                if (!ecs.isEntityAlive(entity)) continue;
            } else {
                auto& stored = std::get<ecs::StoredEntity>(entry);
                --storedEntities;
                storedBytes -= stored.bytes();
                entity = stored.entity;
                // false when it was destroyed while put away
                if (!ecs.restoreEntity(stored)) continue;
            }
            if (auto* member = ecs.tryGetComponent<ChunkMember>(entity)) {
                member->home = coord;
            } else {
                ecs.addComponent<ChunkMember>(entity, ChunkMember{.home = coord});
            }
            matchState(ecs, entity, chunk.state);
            chunk.members.push_back(entity);
        }
    }

    ecs::Entity ChunkMap::adopt(ecs::ECS& ecs, const ecs::Entity entity) {
        if (!generating || !ecs.isEntityAlive(entity) || ecs.hasComponent<ChunkMember>(entity)) {
            return entity;
        }
        auto& chunk = chunks.at(*generating);
        chunk.members.push_back(entity);
        ecs.addComponent<ChunkMember>(entity, ChunkMember{.home = *generating});
        matchState(ecs, entity, chunk.state);
        return entity;
    }

    bool ChunkMap::takeIn(ecs::ECS& ecs, const ecs::Entity entity) {
        if (!ecs.isEntityAlive(entity) || ecs.hasComponent<ChunkMember>(entity)) return false;
        const auto* transform = ecs.tryGetComponent<ecs::Transform>(entity);
        if (!transform) return false;
        const auto coord = grid.coordOf(transform->getPosition());
        const auto found = chunks.find(coord);
        if (found == chunks.end() || found->second.state == ChunkState::Queued) return false;
        found->second.members.push_back(entity);
        ecs.addComponent<ChunkMember>(entity, ChunkMember{.home = coord});
        matchState(ecs, entity, found->second.state);
        return true;
    }

    const Chunk* ChunkMap::find(const ChunkCoord chunk) const {
        const auto found = chunks.find(chunk);
        return found == chunks.end() ? nullptr : &found->second;
    }

    std::optional<ChunkState> ChunkMap::stateOf(const ChunkCoord chunk) const {
        const auto* found = find(chunk);
        return found ? std::optional(found->state) : std::nullopt;
    }

    std::size_t ChunkMap::count(const ChunkState state) const {
        return static_cast<std::size_t>(
            std::ranges::count_if(chunks, [state](const auto& entry) { return entry.second.state == state; }));
    }

    std::size_t ChunkMap::memberCount(ecs::ECS& ecs, const ChunkCoord coord, const Chunk& chunk) const {
        return static_cast<std::size_t>(std::ranges::count_if(
            chunk.members, [&](const ecs::Entity entity) { return memberOf(ecs, entity, coord) != nullptr; }));
    }
}
