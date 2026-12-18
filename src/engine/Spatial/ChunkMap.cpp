#include "engine/Spatial/ChunkMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <utility>

#include <SFML/System/Vector2.hpp>

#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/Recipe.h"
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

        // frozen unless its chunk is active
        void matchState(ecs::ECS& ecs, const ecs::Entity entity, const ChunkState state) {
            if (state == ChunkState::Active) {
                ecs.removeComponent<Dormant>(entity);
            } else if (!ecs.hasComponent<Dormant>(entity)) {
                ecs.addComponent<Dormant>(entity);
            }
        }

        // makes the entity a member of the chunk, frozen to match it
        void join(ecs::ECS& ecs, const ecs::Entity entity, const ChunkCoord coord, const ChunkState state) {
            if (auto* member = ecs.tryGetComponent<ChunkMember>(entity)) {
                member->home = coord;
            } else {
                ecs.addComponent<ChunkMember>(entity, ChunkMember{.home = coord});
            }
            matchState(ecs, entity, state);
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
        stored.clear();
        runSeed = seed;
        origin = start;
        view = active = load = unload = span = {};
        groups.clear();
        groupIndex.clear();
    }

    std::vector<ChunkRecord> ChunkMap::exportChunks(ecs::ECS& ecs, const LeavingEntity& leaving, std::size_t* skipped) {
        std::vector<ChunkRecord> records;
        std::unordered_map<ChunkCoord, std::size_t, ChunkCoordHash> recordOf;
        for (const auto& [coord, chunk] : chunks) {
            // not filled yet: it is generated (or filled from the store) as usual
            if (chunk.state == ChunkState::Queued) continue;
            recordOf.emplace(coord, records.size());
            records.push_back({.coord = coord, .generator = chunk.generator, .entities = {}});
        }
        // the members and the loose ones first (by the chunk they lie in), then they are saved
        std::vector<std::pair<ecs::Entity, std::size_t>> members;
        ecs.view<ChunkMember>().each([&](const ecs::Entity entity, const ChunkMember& member) {
            if (const auto found = recordOf.find(member.home); found != recordOf.end()) {
                members.emplace_back(entity, found->second);
            }
        });
        std::size_t left = 0;
        ecs.view<ecs::Recipe, ecs::Transform>(ecs::exclude<ChunkMember>).each(
            [&](const ecs::Entity entity, const ecs::Recipe&, const ecs::Transform& transform) {
                if (const auto found = recordOf.find(grid.coordOf(transform.getPosition())); found != recordOf.end()) {
                    members.emplace_back(entity, found->second);
                } else {
                    ++left;
                }
            });
        for (const auto& [entity, record] : members) {
            auto saved = leaving && leaving(ecs, entity) ? std::nullopt : saves::saveEntity(ecs, entity);
            if (saved) {
                records[record].entities.push_back(std::move(*saved));
            } else {
                ++left;
            }
        }
        stored.exportTo(ecs, leaving, records, left);
        if (skipped) *skipped = left;
        return records;
    }

    void ChunkMap::importChunks(const std::uint64_t seed, const ChunkCoord start, std::vector<ChunkRecord> records) {
        reset(seed, start);
        stored.importFrom(std::move(records));
    }

    std::uint64_t ChunkMap::seedOf(const ChunkCoord chunk) const {
        const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.x));
        const auto y = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.y));
        return mix(runSeed ^ mix(x << 32 | y));
    }

    int ChunkMap::distanceFromOrigin(const ChunkCoord chunk) const {
        return std::max(std::abs(chunk.x - origin.x), std::abs(chunk.y - origin.y));
    }

    ChunkRange ChunkMap::unitOf(const ChunkCoord chunk) const {
        const auto found = groupIndex.find(chunk);
        return found == groupIndex.end() ? ChunkRange{chunk, chunk} : groups[found->second];
    }

    void ChunkMap::update(ecs::ECS& ecs, const ChunkRange& viewRange, const ChunkHooks& hooks,
                          const std::optional<std::size_t> budget) {
        view = viewRange;
        active = viewRange.grown(rings.active);
        load = viewRange.grown(rings.load);
        unload = unloadRingFor(viewRange);

        unloadFarUnits(ecs, hooks);
        queueUnits();
        fillUnits(ecs, hooks, budget.value_or(generationsPerStep));
        applyStates(ecs);
        rehomeMovers(ecs);
    }

    // Step 1. A filled chunk stays while its unit reaches the unload ring, a queued one
    // while its unit reaches the load ring.
    void ChunkMap::unloadFarUnits(ecs::ECS& ecs, const ChunkHooks& hooks) {
        struct Leaving {
            std::string generator;
            std::vector<ecs::Entity> members;
        };
        std::unordered_map<ChunkCoord, Leaving, ChunkCoordHash> leaving;
        std::erase_if(chunks, [&](const auto& entry) {
            const auto& [coord, chunk] = entry;
            const bool filled = chunk.state != ChunkState::Queued;
            if (unitOf(coord).overlaps(filled ? unload : load)) return false;
            if (filled) leaving.emplace(coord, Leaving{.generator = chunk.generator, .members = {}});
            return true;
        });
        if (leaving.empty()) return;
        ecs.view<ChunkMember>().each([&](const ecs::Entity entity, const ChunkMember& member) {
            if (const auto found = leaving.find(member.home); found != leaving.end()) {
                found->second.members.push_back(entity);
            }
        });
        // after the view: storing takes the members' components
        for (auto& [coord, chunk] : leaving) {
            stored.put(ecs, coord, std::move(chunk.generator), chunk.members, hooks.leaving);
        }
    }

    // Step 2a. Every unit the load ring reaches, once, with its chunks in the map (new
    // ones queued); and the active span, the active ring grown by the units it reaches.
    void ChunkMap::queueUnits() {
        units.clear();
        span = active;
        load.forEach([this](const ChunkCoord coord) {
            const auto unit = unitOf(coord);
            // a group comes up at each of its chunks in the load ring: take it at the first
            if (unit.overlap(load).min != coord) return;
            units.push_back(unit);
            unit.forEach([this](const ChunkCoord chunk) { chunks.try_emplace(chunk); });
            if (unit.overlaps(active)) span = span.merged(unit);
        });
    }

    // Step 2b. Nearest to the middle of the view first, a group counting as near as its
    // nearest chunk and coming before single chunks as near; ties go by position, so the
    // order is the same every time.
    void ChunkMap::fillUnits(ecs::ECS& ecs, const ChunkHooks& hooks, const std::size_t budget) {
        const sf::Vector2f middle{static_cast<float>(view.min.x + view.max.x) / 2.f,
                                  static_cast<float>(view.min.y + view.max.y) / 2.f};
        const auto distance = [&](const ChunkRange& unit) {
            const float dx = std::clamp(middle.x, static_cast<float>(unit.min.x), static_cast<float>(unit.max.x)) - middle.x;
            const float dy = std::clamp(middle.y, static_cast<float>(unit.min.y), static_cast<float>(unit.max.y)) - middle.y;
            return dx * dx + dy * dy;
        };
        std::ranges::sort(units, {}, [&](const ChunkRange& unit) {
            return std::tuple(distance(unit), unit.count() == 1, unit.min.y, unit.min.x);
        });

        std::size_t ahead = 0; // chunks filled beyond the active ring
        for (const auto& unit : units) {
            // a unit the player is about to reach can't wait for its turn
            const bool awake = unit.overlaps(active);
            unit.forEach([&](const ChunkCoord coord) {
                auto& chunk = chunks.at(coord);
                if (chunk.state != ChunkState::Queued) return;
                if (!awake) {
                    if (ahead == budget) return;
                    ++ahead;
                }
                fill(ecs, coord, chunk, awake ? ChunkState::Active : ChunkState::Loaded, hooks);
            });
        }
    }

    void ChunkMap::fill(ecs::ECS& ecs, const ChunkCoord coord, Chunk& chunk, const ChunkState state,
                        const ChunkHooks& hooks) {
        // set first, so what the generator makes can join the chunk
        chunk.state = state;
        if (auto restored = stored.take(ecs, coord, hooks.make)) {
            chunk.generator = std::move(restored->generator);
            for (const auto entity : restored->entities) join(ecs, entity, coord, state);
            return;
        }
        if (hooks.generate) hooks.generate(coord, chunk);
    }

    // Step 3. Members are only woken or frozen when a chunk changed: the rest already match.
    void ChunkMap::applyStates(ecs::ECS& ecs) {
        bool changed = false;
        for (auto& [coord, chunk] : chunks) {
            if (chunk.state == ChunkState::Queued) continue;
            const auto wanted = unitOf(coord).overlaps(active) ? ChunkState::Active : ChunkState::Loaded;
            changed = changed || chunk.state != wanted;
            chunk.state = wanted;
        }
        if (!changed) return;
        ecs.view<ChunkMember>().each([&](const ecs::Entity entity, const ChunkMember& member) {
            if (const auto state = stateOf(member.home)) matchState(ecs, entity, *state);
        });
    }

    // Step 4. Only what is awake moves. A member that moved into a chunk not filled yet
    // stays its old chunk's until that one is filled.
    void ChunkMap::rehomeMovers(ecs::ECS& ecs) {
        ecs.view<ChunkMember, ecs::Transform>(ecs::exclude<Dormant>).each(
            [&](const ecs::Entity entity, ChunkMember& member, const ecs::Transform& transform) {
                const auto there = grid.coordOf(transform.getPosition());
                if (there == member.home) return;
                const auto* chunk = find(there);
                if (!chunk || chunk->state == ChunkState::Queued) return;
                member.home = there;
                matchState(ecs, entity, chunk->state); // Dormant isn't walked here, so this is fine
            });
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

    bool ChunkMap::addMember(ecs::ECS& ecs, const ecs::Entity entity, const ChunkCoord coord) {
        const auto* chunk = find(coord);
        if (!chunk || chunk->state == ChunkState::Queued) return false;
        if (!ecs.isEntityAlive(entity) || ecs.hasComponent<ChunkMember>(entity)) return false;
        join(ecs, entity, coord, chunk->state);
        return true;
    }

    bool ChunkMap::addMember(ecs::ECS& ecs, const ecs::Entity entity) {
        if (!ecs.isEntityAlive(entity)) return false;
        const auto* transform = ecs.tryGetComponent<ecs::Transform>(entity);
        return transform && addMember(ecs, entity, grid.coordOf(transform->getPosition()));
    }

    std::vector<ecs::Entity> ChunkMap::membersOf(ecs::ECS& ecs, const ChunkCoord coord) {
        std::vector<ecs::Entity> members;
        ecs.view<ChunkMember>().each([&](const ecs::Entity entity, const ChunkMember& member) {
            if (member.home == coord) members.push_back(entity);
        });
        return members;
    }

    std::size_t ChunkMap::memberCount(ecs::ECS& ecs, const ChunkCoord coord) {
        std::size_t count = 0;
        ecs.view<ChunkMember>().each([&](ecs::Entity, const ChunkMember& member) { count += member.home == coord; });
        return count;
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
}
