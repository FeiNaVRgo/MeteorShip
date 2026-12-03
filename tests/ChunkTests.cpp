// The chunks' lives (ChunkMap): the rings around the view, generating a few at a time,
// freezing what lies in chunks that are only loaded, remembering what the player took,
// and releasing what wanders off. Also the pieces under them: views that leave out a
// component, per-chunk random streams, and picking a generator.

#include "TestFramework.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <span>
#include <set>
#include <string>
#include <vector>

#include "Components/ChunkMember.h"
#include "Components/Transform.h"
#include "Content/DefinitionLoader.h"
#include "ECS/ECS.h"
#include "Scripting/ScriptManager.h"
#include "Systems/Spatial/ChunkMap.h"
#include "Systems/Spatial/ChunkSystem.h"
#include "Utility/AssetManager.h"
#include "Utility/DataPath.h"
#include "Utility/Random.h"

using namespace ms;
using systems::ChunkCoord;
using systems::ChunkRange;
using systems::ChunkState;

namespace {
    constexpr float Size = 100.f;

    // the view reaching into exactly one chunk
    ChunkRange viewAt(const int x, const int y) { return {{x, y}, {x, y}}; }

    // a generator that makes `perChunk` entities in the middle of every chunk and notes
    // which chunks it filled
    struct Filler {
        ecs::ECS& ecs;
        systems::ChunkMap& chunks;
        int perChunk = 1;
        std::vector<ChunkCoord> filled;

        void operator()(const ChunkCoord coord, systems::Chunk&) {
            filled.push_back(coord);
            for (int i = 0; i < perChunk; ++i) {
                const auto entity = ecs.createEntity();
                ecs.addComponent<components::Transform>(entity).setPosition(
                    {(static_cast<float>(coord.x) + 0.5f) * Size, (static_cast<float>(coord.y) + 0.5f) * Size});
                chunks.adopt(ecs, entity);
            }
        }
    };

    // the entities a chunk made that are still alive
    std::vector<ecs::Entity> aliveIn(ecs::ECS& ecs, const systems::ChunkMap& chunks, const ChunkCoord coord) {
        std::vector<ecs::Entity> alive;
        if (const auto* chunk = chunks.find(coord)) {
            for (const auto entity : chunk->made) {
                if (ecs.isEntityAlive(entity)) alive.push_back(entity);
            }
        }
        return alive;
    }
}

TEST(view_can_leave_out_a_component) {
    ecs::ECS ecs;
    const auto awake = ecs.createEntity();
    const auto asleep = ecs.createEntity();
    ecs.addComponent<components::Transform>(awake);
    ecs.addComponent<components::Transform>(asleep);
    ecs.addComponent<components::Dormant>(asleep);
    std::vector<ecs::Entity> seen;
    ecs.view<components::Transform>(ecs::exclude<components::Dormant>)
        .each([&](const ecs::Entity entity, components::Transform&) { seen.push_back(entity); });
    CHECK(seen.size() == 1 && !seen.empty() && seen.front() == awake);
    CHECK(ecs.view<components::Transform>(ecs::exclude<components::Dormant>).count() == 1);
    CHECK(ecs.count<components::Transform>() == 2);
}

TEST(scoped_random_stream_leaves_the_run_stream_where_it_was) {
    utility::Random expected(42), random(42);
    (void)expected.uniform();
    (void)random.uniform();
    float inside = 0.f;
    {
        const utility::ScopedRandomStream stream(random, 7);
        inside = random.uniform();
        (void)random.uniform();
    }
    CHECK(random.uniform() == expected.uniform()); // as if nothing had drawn in between
    CHECK(random.seed() == 42);
    utility::Random seven(7);
    CHECK(inside == seven.uniform()); // and the stream inside only depends on its seed
}

TEST(chunk_rings_follow_the_view) {
    ecs::ECS ecs;
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 100);
    // load ring: the view's chunk and 2 more on every side; active: 1 more on every side
    CHECK(chunks.size() == 25);
    CHECK(filler.filled.size() == 25);
    CHECK(chunks.count(ChunkState::Active) == 9);
    CHECK(chunks.count(ChunkState::Loaded) == 16);
    CHECK(chunks.stateOf({1, -1}) == ChunkState::Active);
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Loaded);
    CHECK(!chunks.stateOf({3, 0}));
    CHECK((chunks.keepRange() == ChunkRange{{-3, -3}, {3, 3}}));

    // one chunk right: x = -2 is past the load ring but inside the unload ring, so it stays
    chunks.update(ecs, viewAt(1, 0), std::ref(filler), 100);
    CHECK(chunks.stateOf({-2, 0}) == ChunkState::Loaded);
    CHECK(chunks.stateOf({0, 0}) == ChunkState::Active);
    CHECK(chunks.stateOf({-1, 0}) == ChunkState::Loaded); // left the active ring
    CHECK(chunks.stateOf({3, 0}) == ChunkState::Loaded);  // new, generated ahead
    // another one: now x = -2 is past the unload ring
    chunks.update(ecs, viewAt(2, 0), std::ref(filler), 100);
    CHECK(!chunks.stateOf({-2, 0}));
    CHECK(chunks.stateOf({-1, 0}) == ChunkState::Loaded);
}

TEST(chunk_generation_waits_its_turn_except_in_the_active_ring) {
    ecs::ECS ecs;
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 0);
    CHECK(filler.filled.size() == 9); // the active ring can't wait
    CHECK(chunks.count(ChunkState::Queued) == 16);
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 2);
    CHECK(filler.filled.size() == 11);
    CHECK(chunks.count(ChunkState::Queued) == 14);
    // the nearest first: the two made were next to the active ring's edge, not corners
    for (std::size_t i = 9; i < filler.filled.size(); ++i) {
        const auto [x, y] = filler.filled[i];
        CHECK(std::abs(x) + std::abs(y) == 2);
    }
    // a queued chunk the view moves away from before its turn is dropped, not generated
    chunks.update(ecs, viewAt(10, 0), std::ref(filler), 0);
    CHECK(!chunks.stateOf({-2, -2}));
}

TEST(loaded_chunks_freeze_what_they_hold) {
    ecs::ECS ecs;
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 100);
    const auto inActive = aliveIn(ecs, chunks, {1, 0});
    const auto inLoaded = aliveIn(ecs, chunks, {2, 0});
    CHECK(inActive.size() == 1 && inLoaded.size() == 1);
    CHECK(!ecs.hasComponent<components::Dormant>(inActive.front()));
    CHECK(ecs.hasComponent<components::Dormant>(inLoaded.front()));
    const auto& member = ecs.getComponent<components::ChunkMember>(inLoaded.front());
    CHECK((member.home == ChunkCoord{2, 0}) && member.index == 0 && !member.released);

    // the view moves right: (2, 0) wakes, (-1, 0) falls asleep
    chunks.update(ecs, viewAt(1, 0), std::ref(filler), 100);
    CHECK(!ecs.hasComponent<components::Dormant>(inLoaded.front()));
    CHECK(ecs.hasComponent<components::Dormant>(aliveIn(ecs, chunks, {-1, 0}).front()));
}

TEST(chunks_remember_what_was_taken) {
    ecs::ECS ecs;
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks, 3};
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 100);
    const ChunkCoord coord{1, 0};
    const auto first = aliveIn(ecs, chunks, coord);
    CHECK(first.size() == 3);
    ecs.destroyEntity(first[1]); // killed or collected

    // far enough away that the chunk unloads: the rest leave the world with it
    chunks.update(ecs, viewAt(20, 0), std::ref(filler), 100);
    CHECK(!chunks.stateOf(coord));
    CHECK(!ecs.isEntityAlive(first[0]) && !ecs.isEntityAlive(first[2]));
    CHECK(chunks.takenCount(coord) == 1);
    CHECK(chunks.recordCount() >= 1);

    // back again: made anew, all but the one that was taken
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 100);
    const auto* chunk = chunks.find(coord);
    CHECK(chunk != nullptr);
    if (chunk) {
        CHECK(chunk->made.size() == 3);
        CHECK(chunk->made[1] == ecs::NullEntity);
        CHECK(ecs.isEntityAlive(chunk->made[0]) && ecs.isEntityAlive(chunk->made[2]));
    }
    // chunks where nothing was taken keep no record
    CHECK(chunks.takenCount({-1, 0}) == 0);
}

TEST(what_leaves_its_chunk_is_released) {
    ecs::ECS ecs;
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 100);
    const auto wanderer = aliveIn(ecs, chunks, {1, 0}).front();
    ecs.getComponent<components::Transform>(wanderer).setPosition({-0.5f * Size, 0.5f * Size}); // into (-1, 0)
    chunks.update(ecs, viewAt(0, 0), std::ref(filler), 100);
    CHECK(ecs.getComponent<components::ChunkMember>(wanderer).released);
    CHECK(chunks.ownedCount(ecs, *chunks.find({1, 0})) == 0);

    // its chunk unloading doesn't take it along, and counts it as gone
    chunks.update(ecs, viewAt(20, 0), std::ref(filler), 100);
    CHECK(ecs.isEntityAlive(wanderer));
    CHECK(chunks.takenCount({1, 0}) == 1);
}

TEST(adopting_only_works_while_a_chunk_is_generated) {
    ecs::ECS ecs;
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    const auto entity = ecs.createEntity();
    CHECK(chunks.adopt(ecs, entity) == entity);
    CHECK(!ecs.hasComponent<components::ChunkMember>(entity));
    CHECK(!chunks.generatingChunk());
}

TEST(chunk_seeds_depend_on_the_run_and_the_chunk) {
    systems::ChunkMap chunks{systems::ChunkGrid(Size)};
    chunks.reset(1234, {0, 0});
    const auto seed = chunks.seedOf({3, -2});
    CHECK(seed == chunks.seedOf({3, -2}));
    std::set<std::uint64_t> seeds;
    for (int x = -3; x <= 3; ++x) {
        for (int y = -3; y <= 3; ++y) seeds.insert(chunks.seedOf({x, y}));
    }
    CHECK(seeds.size() == 49);
    chunks.reset(1235, {0, 0});
    CHECK(chunks.seedOf({3, -2}) != seed);
    chunks.reset(1234, {5, 5});
    CHECK(chunks.seedOf({3, -2}) == seed); // where the run starts only changes distances
    CHECK(chunks.distanceFromOrigin({3, -2}) == 7);
}

TEST(chunk_generators_are_picked_by_weight_where_they_fit) {
    std::vector<content::ChunkGeneratorDefinition> generators{
        {.id = "near", .weight = 1.f, .maxDistance = 2},
        {.id = "far", .weight = 3.f, .minDistance = 3},
        {.id = "never", .weight = 0.f},
    };
    utility::Random random(9);
    int far = 0;
    for (int i = 0; i < 400; ++i) {
        const auto* close = systems::ChunkSystem::pick(generators, 1, random);
        CHECK(close && close->id == "near");
        const auto* away = systems::ChunkSystem::pick(generators, 5, random);
        CHECK(away && away->id == "far");
        far += away && away->id == "far";
    }
    CHECK(far == 400);
    generators[0].maxDistance = -1;
    int nearPicks = 0;
    for (int i = 0; i < 4000; ++i) nearPicks += systems::ChunkSystem::pick(generators, 5, random)->id == "near";
    CHECK(nearPicks > 800 && nearPicks < 1200); // about a quarter
    CHECK(systems::ChunkSystem::pick(std::span(generators).subspan(2), 0, random) == nullptr);
}

TEST(shipped_chunk_generators_load) {
    utility::initDataRoot();
    scripting::ScriptManager scripts;
    const utility::AssetManager assets;
    const auto generators = content::DefinitionLoader{scripts, assets}.loadChunkGenerators();
    std::set<std::string> ids;
    for (const auto& generator : generators) ids.insert(generator.id);
    CHECK(ids.contains("open_space") && ids.contains("scrap_cache") && ids.contains("picket_post"));
    // something fits every distance, so no chunk is left without a generator
    for (int distance = 0; distance < 20; ++distance) {
        CHECK(std::ranges::any_of(generators, [distance](const auto& g) { return g.fits(distance); }));
    }
}
