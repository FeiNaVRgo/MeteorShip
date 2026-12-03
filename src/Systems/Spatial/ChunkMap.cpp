#include "ChunkMap.h"

#include <algorithm>
#include <cmath>

#include "Components/ChunkMember.h"
#include "Components/Transform.h"

namespace ms::systems {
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
        taken.clear();
        runSeed = seed;
        origin = start;
        view = active = load = keep = {};
        generating.reset();
    }

    std::uint64_t ChunkMap::seedOf(const ChunkCoord chunk) const {
        const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.x));
        const auto y = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.y));
        return mix(runSeed ^ mix(x << 32 | y));
    }

    int ChunkMap::distanceFromOrigin(const ChunkCoord chunk) const {
        return std::max(std::abs(chunk.x - origin.x), std::abs(chunk.y - origin.y));
    }

    bool ChunkMap::isTaken(const ChunkCoord chunk, const std::uint32_t index) const {
        const auto found = taken.find(chunk);
        return found != taken.end() && std::ranges::binary_search(found->second, index);
    }

    void ChunkMap::removeEntity(ecs::ECS& ecs, const ecs::Entity entity) const {
        if (remover) {
            remover(entity);
        } else {
            ecs.destroyEntity(entity);
        }
    }

    void ChunkMap::update(ecs::ECS& ecs, const ChunkRange& viewRange, const Generate& generate,
                          const std::size_t budget) {
        view = viewRange;
        active = viewRange.grown(rings.active);
        load = viewRange.grown(std::max(rings.load, rings.active));
        keep = viewRange.grown(std::max({rings.unload, rings.load, rings.active}));

        // out past the unload ring: gone; still queued but out of the load ring: no longer wanted
        for (auto it = chunks.begin(); it != chunks.end();) {
            const auto& [coord, chunk] = *it;
            const bool wanted = chunk.state == ChunkState::Queued ? load.contains(coord) : keep.contains(coord);
            if (wanted) {
                ++it;
                continue;
            }
            unload(ecs, coord, chunk);
            it = chunks.erase(it);
        }

        queued.clear();
        load.forEach([this](const ChunkCoord coord) {
            if (chunks.try_emplace(coord).first->second.state == ChunkState::Queued) queued.push_back(coord);
        });

        // nearest to the middle of the view first
        const float middleX = static_cast<float>(view.min.x + view.max.x) / 2.f;
        const float middleY = static_cast<float>(view.min.y + view.max.y) / 2.f;
        std::ranges::sort(queued, {}, [&](const ChunkCoord coord) {
            const float dx = static_cast<float>(coord.x) - middleX;
            const float dy = static_cast<float>(coord.y) - middleY;
            return dx * dx + dy * dy;
        });
        std::size_t ahead = 0;
        for (const auto coord : queued) {
            const bool inActive = active.contains(coord);
            // a chunk the player is about to reach can't wait for its turn
            if (!inActive && ahead >= budget) continue;
            if (!inActive) ++ahead;
            auto& chunk = chunks.at(coord);
            chunk.state = inActive ? ChunkState::Active : ChunkState::Loaded;
            const GeneratingScope scope(generating, coord);
            if (generate) generate(coord, chunk);
        }

        for (auto& [coord, chunk] : chunks) {
            if (chunk.state == ChunkState::Queued) continue;
            const auto wanted = active.contains(coord) ? ChunkState::Active : ChunkState::Loaded;
            if (chunk.state != wanted) setState(ecs, chunk, wanted);
            if (chunk.state == ChunkState::Active) releaseWanderers(ecs, coord, chunk);
        }
    }

    void ChunkMap::setState(ecs::ECS& ecs, Chunk& chunk, const ChunkState state) const {
        for (const auto entity : chunk.made) {
            const auto* member = ecs.tryGetComponent<components::ChunkMember>(entity);
            if (!member || member->released) continue;
            if (state == ChunkState::Active) {
                ecs.removeComponent<components::Dormant>(entity);
            } else if (!ecs.hasComponent<components::Dormant>(entity)) {
                ecs.addComponent<components::Dormant>(entity);
            }
        }
        chunk.state = state;
    }

    void ChunkMap::releaseWanderers(ecs::ECS& ecs, const ChunkCoord coord, const Chunk& chunk) const {
        for (const auto entity : chunk.made) {
            auto* member = ecs.tryGetComponent<components::ChunkMember>(entity);
            if (!member || member->released) continue;
            const auto* transform = ecs.tryGetComponent<components::Transform>(entity);
            if (!transform || grid.coordOf(transform->getPosition()) == coord) continue;
            member->released = true;
            ecs.removeComponent<components::Dormant>(entity);
        }
    }

    void ChunkMap::unload(ecs::ECS& ecs, const ChunkCoord coord, const Chunk& chunk) {
        auto& gone = taken[coord];
        for (std::uint32_t index = 0; index < chunk.made.size(); ++index) {
            const auto entity = chunk.made[index];
            if (entity == ecs::NullEntity) continue; // taken on an earlier visit, already noted
            const auto* member = ecs.tryGetComponent<components::ChunkMember>(entity);
            if (!member || member->released) {
                gone.push_back(index);
                continue;
            }
            removeEntity(ecs, entity);
        }
        std::ranges::sort(gone);
        gone.erase(std::ranges::unique(gone).begin(), gone.end());
        if (gone.empty()) taken.erase(coord);
    }

    ecs::Entity ChunkMap::adopt(ecs::ECS& ecs, const ecs::Entity entity) {
        if (!generating || !ecs.isEntityAlive(entity) || ecs.hasComponent<components::ChunkMember>(entity)) {
            return entity;
        }
        auto& chunk = chunks.at(*generating);
        const auto index = static_cast<std::uint32_t>(chunk.made.size());
        if (isTaken(*generating, index)) {
            chunk.made.push_back(ecs::NullEntity);
            // frozen until the removal goes through, so it can't act in the meantime
            if (!ecs.hasComponent<components::Dormant>(entity)) ecs.addComponent<components::Dormant>(entity);
            removeEntity(ecs, entity);
            return ecs::NullEntity;
        }
        chunk.made.push_back(entity);
        ecs.addComponent<components::ChunkMember>(entity, components::ChunkMember{.home = *generating, .index = index});
        if (chunk.state != ChunkState::Active) ecs.addComponent<components::Dormant>(entity);
        return entity;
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

    std::size_t ChunkMap::takenCount(const ChunkCoord chunk) const {
        const auto found = taken.find(chunk);
        return found == taken.end() ? 0 : found->second.size();
    }

    std::size_t ChunkMap::ownedCount(ecs::ECS& ecs, const Chunk& chunk) const {
        return static_cast<std::size_t>(std::ranges::count_if(chunk.made, [&ecs](const ecs::Entity entity) {
            const auto* member = ecs.tryGetComponent<components::ChunkMember>(entity);
            return member && !member->released;
        }));
    }
}
