// The chunks' lives (ChunkMap): the rings around the view, generating a few at a time,
// freezing the members of chunks that are only loaded, storing unloaded chunks as they
// were left (ChunkStore), and handing a member that moves over to the chunk it is in. Also
// the pieces under them: views that leave out a component, per-chunk random streams, and
// picking a generator.

#include "TestFramework.h"
#include "engine/ECS/Recipe.h"
#include "engine/Saves/SavedEntity.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <set>
#include <string>
#include <vector>

#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/Transform.h"
#include "game/Content/DefinitionLoader.h"
#include "engine/ECS/ECS.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Spatial/ChunkMap.h"
#include "game/World/ChunkContent.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"
#include "engine/Core/Random.h"

using namespace ms;
using engine::spatial::ChunkCoord;
using engine::spatial::ChunkRange;
using engine::spatial::ChunkState;

namespace {
    constexpr float Size = 100.f;

    // the view reaching into exactly one chunk
    ChunkRange viewAt(const int x, const int y) { return {{x, y}, {x, y}}; }

    // what the recipe tests save with an entity, besides its Transform
    struct MS_COMPONENT_WITH(.save = true) Kind {
        int value = 0;
    };

    // a generator that makes `perChunk` entities in the middle of every chunk and notes
    // which chunks it filled; hooks() hands it to the chunk map with leaving and make,
    // which tests set. With keptWhole, every entity it makes has a Recipe that keeps it
    // whole in memory (and a Kind of 3), so a saved run has it.
    struct Filler {
        engine::ecs::ECS& ecs;
        engine::spatial::ChunkMap& chunks;
        int perChunk = 1;
        bool keptWhole = false;
        std::vector<ChunkCoord> filled;
        engine::spatial::LeavingEntity leaving;
        engine::spatial::MakeEntity make;

        [[nodiscard]] engine::spatial::ChunkHooks hooks() {
            return {.planSector = {}, .generate = std::ref(*this), .leaving = leaving, .make = make};
        }

        void operator()(const ChunkCoord coord, engine::spatial::Chunk&) {
            filled.push_back(coord);
            for (int i = 0; i < perChunk; ++i) {
                const auto entity = ecs.createEntity();
                ecs.addComponent<engine::ecs::Transform>(entity).setPosition(
                    {(static_cast<float>(coord.x) + 0.5f) * Size, (static_cast<float>(coord.y) + 0.5f) * Size});
                if (keptWhole) {
                    ecs.addComponent<engine::ecs::Recipe>(entity, engine::ecs::Recipe{.kind = "kind", .keepWhole = true});
                    ecs.addComponent<Kind>(entity, Kind{3});
                }
                chunks.addMember(ecs, entity, coord);
            }
        }
    };

    // a chunk's members, oldest first
    std::vector<engine::ecs::Entity> aliveIn(engine::ecs::ECS& ecs, const engine::spatial::ChunkMap&, const ChunkCoord coord) {
        auto alive = engine::spatial::ChunkMap::membersOf(ecs, coord);
        std::ranges::sort(alive);
        return alive;
    }

    sf::Vector2f middleOf(const ChunkCoord coord) {
        return {(static_cast<float>(coord.x) + 0.5f) * Size, (static_cast<float>(coord.y) + 0.5f) * Size};
    }
}

TEST(view_can_leave_out_a_component) {
    engine::ecs::ECS ecs;
    const auto awake = ecs.createEntity();
    const auto asleep = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(awake);
    ecs.addComponent<engine::ecs::Transform>(asleep);
    ecs.addComponent<engine::spatial::Dormant>(asleep);
    std::vector<engine::ecs::Entity> seen;
    ecs.view<engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>)
        .each([&](const engine::ecs::Entity entity, engine::ecs::Transform&) { seen.push_back(entity); });
    CHECK(seen.size() == 1 && !seen.empty() && seen.front() == awake);
    CHECK(ecs.view<engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).count() == 1);
    CHECK(ecs.count<engine::ecs::Transform>() == 2);
}

TEST(scoped_random_stream_leaves_the_run_stream_where_it_was) {
    engine::core::Random expected(42), random(42);
    (void)expected.uniform();
    (void)random.uniform();
    float inside = 0.f;
    {
        const engine::core::ScopedRandomStream stream(random, 7);
        inside = random.uniform();
        (void)random.uniform();
    }
    CHECK(random.uniform() == expected.uniform()); // as if nothing had drawn in between
    CHECK(random.seed() == 42);
    engine::core::Random seven(7);
    CHECK(inside == seven.uniform()); // and the stream inside only depends on its seed
}

TEST(chunk_rings_follow_the_view) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    // load ring: the view's chunk and 2 more on every side; active: 1 more on every side
    CHECK(chunks.size() == 25);
    CHECK(filler.filled.size() == 25);
    CHECK(chunks.count(ChunkState::Active) == 9);
    CHECK(chunks.count(ChunkState::Loaded) == 16);
    CHECK(chunks.stateOf({1, -1}) == ChunkState::Active);
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Loaded);
    CHECK(!chunks.stateOf({3, 0}));
    CHECK((chunks.unloadRing() == ChunkRange{{-3, -3}, {3, 3}}));

    // one chunk right: x = -2 is past the load ring but inside the unload ring, so it stays
    chunks.update(ecs, viewAt(1, 0), filler.hooks(), 100);
    CHECK(chunks.stateOf({-2, 0}) == ChunkState::Loaded);
    CHECK(chunks.stateOf({0, 0}) == ChunkState::Active);
    CHECK(chunks.stateOf({-1, 0}) == ChunkState::Loaded); // left the active ring
    CHECK(chunks.stateOf({3, 0}) == ChunkState::Loaded);  // new, generated ahead
    // another one: now x = -2 is past the unload ring
    chunks.update(ecs, viewAt(2, 0), filler.hooks(), 100);
    CHECK(!chunks.stateOf({-2, 0}));
    CHECK(chunks.stateOf({-1, 0}) == ChunkState::Loaded);
}

TEST(chunk_generation_waits_its_turn_except_in_the_active_ring) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0);
    CHECK(filler.filled.size() == 9); // the active ring can't wait
    CHECK(chunks.count(ChunkState::Queued) == 16);
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 2);
    CHECK(filler.filled.size() == 11);
    CHECK(chunks.count(ChunkState::Queued) == 14);
    // the nearest first: the two made were next to the active ring's edge, not corners
    for (std::size_t i = 9; i < filler.filled.size(); ++i) {
        const auto [x, y] = filler.filled[i];
        CHECK(std::abs(x) + std::abs(y) == 2);
    }
    // a queued chunk the view moves away from before its turn is dropped, not generated
    chunks.update(ecs, viewAt(10, 0), filler.hooks(), 0);
    CHECK(!chunks.stateOf({-2, -2}));
}

TEST(loaded_chunks_freeze_what_they_hold) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto inActive = aliveIn(ecs, chunks, {1, 0});
    const auto inLoaded = aliveIn(ecs, chunks, {2, 0});
    CHECK(inActive.size() == 1 && inLoaded.size() == 1);
    CHECK(!ecs.hasComponent<engine::spatial::Dormant>(inActive.front()));
    CHECK(ecs.hasComponent<engine::spatial::Dormant>(inLoaded.front()));
    const auto& member = ecs.getComponent<engine::spatial::ChunkMember>(inLoaded.front());
    CHECK((member.home == ChunkCoord{2, 0}));

    // the view moves right: (2, 0) wakes, (-1, 0) falls asleep
    chunks.update(ecs, viewAt(1, 0), filler.hooks(), 100);
    CHECK(!ecs.hasComponent<engine::spatial::Dormant>(inLoaded.front()));
    CHECK(ecs.hasComponent<engine::spatial::Dormant>(aliveIn(ecs, chunks, {-1, 0}).front()));
}

TEST(unloaded_chunks_come_back_as_they_were_left) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks, 3};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const ChunkCoord coord{1, 0};
    const auto first = aliveIn(ecs, chunks, coord);
    CHECK(first.size() == 3);
    ecs.destroyEntity(first[1]); // killed or collected
    ecs.getComponent<engine::ecs::Transform>(first[2]).setPosition(middleOf(coord) + sf::Vector2f(10.f, 0.f));
    const auto generated = filler.filled.size();

    // far enough away that the chunk unloads: what is left is stored, alive but bare
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    CHECK(!chunks.stateOf(coord));
    CHECK(chunks.store().contains(coord));
    CHECK(ecs.isEntityAlive(first[0]) && ecs.isEntityAlive(first[2]));
    CHECK(!ecs.hasComponent<engine::ecs::Transform>(first[0]));
    CHECK(!ecs.hasComponent<engine::spatial::ChunkMember>(first[2]));
    CHECK(chunks.store().wholeEntityCount() == 25 * 3 - 1);
    CHECK(chunks.store().byteCount() > 0);
    // a chunk with nothing left in it is stored too, so it isn't generated again
    CHECK(chunks.store().chunkCount() >= 25);

    // back again: the same entities as they were left, and nothing generated anew
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK(filler.filled.size() == generated + 25); // only the chunks around (20, 0) were new
    CHECK(!chunks.store().contains(coord));
    const auto back = aliveIn(ecs, chunks, coord);
    CHECK((back == std::vector{first[0], first[2]}));
    CHECK(ecs.getComponent<engine::ecs::Transform>(first[2]).getPosition() == middleOf(coord) + sf::Vector2f(10.f, 0.f));
    CHECK(!ecs.hasComponent<engine::spatial::Dormant>(first[0])); // (1, 0) is active again
    CHECK(chunks.store().wholeEntityCount() == 25 * 3); // now the chunks around (20, 0) are stored
}

TEST(an_entity_destroyed_while_its_chunk_is_stored_stays_gone) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks, 2};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto first = aliveIn(ecs, chunks, {2, 0});
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    ecs.destroyEntity(first[0]); // a script removed it while it was stored
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK((aliveIn(ecs, chunks, {2, 0}) == std::vector{first[1]}));
}

TEST(a_chunk_restored_straight_into_the_active_ring_is_awake) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto entity = aliveIn(ecs, chunks, {2, 0}).front(); // loaded, so it was stored frozen
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    // a jump straight back, with the chunk in the active ring
    chunks.update(ecs, viewAt(2, 0), filler.hooks(), 0);
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Active);
    CHECK(ecs.hasComponent<engine::ecs::Transform>(entity));
    CHECK(!ecs.hasComponent<engine::spatial::Dormant>(entity));
}

TEST(what_moves_becomes_a_member_of_the_chunk_it_is_in) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto wanderer = aliveIn(ecs, chunks, {1, 0}).front();
    ecs.getComponent<engine::ecs::Transform>(wanderer).setPosition(middleOf({-1, 0}));
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(wanderer).home == ChunkCoord{-1, 0}));
    CHECK(chunks.memberCount(ecs, {1, 0}) == 0);
    CHECK(chunks.memberCount(ecs, {-1, 0}) == 2);

    // into a loaded chunk: frozen there
    ecs.getComponent<engine::ecs::Transform>(wanderer).setPosition(middleOf({-2, 0}));
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(wanderer).home == ChunkCoord{-2, 0}));
    CHECK(ecs.hasComponent<engine::spatial::Dormant>(wanderer));

    // and stored with that chunk, not the one that made it
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    chunks.update(ecs, viewAt(-1, 0), filler.hooks(), 100);
    CHECK(aliveIn(ecs, chunks, {-2, 0}).size() == 2);
    CHECK(chunks.find({1, 0}) && aliveIn(ecs, chunks, {1, 0}).empty());
}

TEST(what_moves_into_a_chunk_not_filled_yet_stays_where_it_was) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0); // only the active ring is filled
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Queued);
    const auto wanderer = aliveIn(ecs, chunks, {1, 0}).front();
    ecs.getComponent<engine::ecs::Transform>(wanderer).setPosition(middleOf({2, 0}));
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0);
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(wanderer).home == ChunkCoord{1, 0}));
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100); // now (2, 0) is generated
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(wanderer).home == ChunkCoord{2, 0}));
}

TEST(only_a_filled_chunk_takes_members) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0); // (2, 0) stays queued
    const auto entity = ecs.createEntity();
    CHECK(!chunks.addMember(ecs, entity, {2, 0})); // not filled yet
    CHECK(!chunks.addMember(ecs, entity, {9, 0})); // not loaded at all
    CHECK(!ecs.hasComponent<engine::spatial::ChunkMember>(entity));
    // any filled chunk, wherever the entity is (it has no Transform here)
    CHECK(chunks.addMember(ecs, entity, {1, 0}));
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(entity).home == ChunkCoord{1, 0}));
    CHECK(!ecs.hasComponent<engine::spatial::Dormant>(entity)); // (1, 0) is active
    CHECK(!chunks.addMember(ecs, entity, {0, 0})); // a member already
    CHECK(!chunks.addMember(ecs, engine::ecs::NullEntity, {0, 0}));
}

TEST(chunk_seeds_depend_on_the_run_and_the_chunk) {
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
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
        {{.id = "near", .weight = 1.f, .maxDistance = 2}, {}},
        {{.id = "far", .weight = 3.f, .minDistance = 3}, {}},
        {{.id = "never", .weight = 0.f}, {}},
    };
    engine::core::Random random(9);
    int far = 0;
    for (int i = 0; i < 400; ++i) {
        const auto* close = world::pickByWeight(generators, 1, random);
        CHECK(close && close->id == "near");
        const auto* away = world::pickByWeight(generators, 5, random);
        CHECK(away && away->id == "far");
        far += away && away->id == "far";
    }
    CHECK(far == 400);
    generators[0].maxDistance = -1;
    int nearPicks = 0;
    for (int i = 0; i < 4000; ++i) nearPicks += world::pickByWeight(generators, 5, random)->id == "near";
    CHECK(nearPicks > 800 && nearPicks < 1200); // about a quarter
    CHECK(world::pickByWeight(std::span(generators).subspan(2), 0, random) == nullptr);
}

TEST(shipped_chunk_generators_load) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    engine::assets::AssetManager assets;
    const auto generators = content::DefinitionLoader{scripts, assets}.loadChunkGenerators();
    std::set<std::string> ids;
    for (const auto& generator : generators) ids.insert(generator.id);
    CHECK(ids.contains("open_space"));
    // something fits every distance, so no chunk is left without a generator
    for (int distance = 0; distance < 20; ++distance) {
        CHECK(std::ranges::any_of(generators, [distance](const auto& g) { return g.fits(distance); }));
    }
}

namespace {
    // an entity a chunk saves to make again: a Recipe, and a Kind it keeps
    void giveRecipe(engine::ecs::ECS& ecs, const engine::ecs::Entity entity, const int value) {
        ecs.addComponent<engine::ecs::Recipe>(entity, engine::ecs::Recipe{.kind = "kind"});
        ecs.addComponent<Kind>(entity, Kind{value});
    }

    // the filler's chunks make saved entities again (a bare entity, then its saved
    // components on it), counting in `made` how many
    void useKindRecipes(Filler& filler, int& made) {
        filler.make = [&ecs = filler.ecs, &made](const engine::saves::SavedEntity& saved, ChunkCoord, std::size_t) {
            ++made;
            CHECK(saved.recipe.kind == "kind");
            const auto entity = ecs.createEntity();
            ecs.addComponent<engine::ecs::Transform>(entity);
            engine::saves::loadComponents(ecs, entity, saved.components);
            return entity;
        };
    }
}

TEST(common_entities_are_stored_as_recipes_and_made_again) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    int made = 0;
    Filler filler{ecs, chunks, 2};
    useKindRecipes(filler, made);
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const ChunkCoord coord{1, 0};
    const auto first = aliveIn(ecs, chunks, coord);
    giveRecipe(ecs, first[0], 7); // one that can be made again
    const auto moved = middleOf(coord) + sf::Vector2f(-20.f, 5.f);
    ecs.getComponent<engine::ecs::Transform>(first[0]).setPosition(moved);

    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    CHECK(!ecs.isEntityAlive(first[0])); // gone, stored as a recipe
    CHECK(ecs.isEntityAlive(first[1]));  // stored whole
    CHECK(chunks.store().recipeCount() == 1);
    CHECK(chunks.store().wholeEntityCount() == 25 * 2 - 1);

    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK(made == 1);
    CHECK(chunks.store().recipeCount() == 0);
    const auto back = aliveIn(ecs, chunks, coord);
    CHECK(back.size() == 2);
    const auto remade = std::ranges::find_if(back, [&](const engine::ecs::Entity e) { return ecs.hasComponent<Kind>(e); });
    CHECK(remade != back.end());
    if (remade != back.end()) {
        CHECK(*remade != first[0]);
        CHECK(ecs.getComponent<Kind>(*remade).value == 7);
        CHECK(ecs.getComponent<engine::ecs::Transform>(*remade).getPosition() == moved);
        CHECK((ecs.getComponent<engine::spatial::ChunkMember>(*remade).home == coord));
        CHECK(!ecs.hasComponent<engine::spatial::Dormant>(*remade));
    }
    CHECK(std::ranges::find(back, first[1]) != back.end());
}

TEST(a_recipe_that_cant_be_made_again_is_dropped) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    int made = 0;
    Filler filler{ecs, chunks};
    useKindRecipes(filler, made);
    filler.make = [&made](const engine::saves::SavedEntity&, ChunkCoord, std::size_t) {
        ++made;
        return engine::ecs::NullEntity; // say, an enemy definition that is gone
    };
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    giveRecipe(ecs, aliveIn(ecs, chunks, {1, 0}).front(), 1);
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK(made == 1);
    CHECK(aliveIn(ecs, chunks, {1, 0}).empty());
    CHECK(chunks.store().recipeCount() == 0);
}

TEST(chunk_groups_must_be_small_and_apart) {
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    CHECK(chunks.addGroup({{4, 0}, {6, 1}}));
    CHECK((chunks.groupOf({5, 1}) == ChunkRange{{4, 0}, {6, 1}}));
    CHECK(!chunks.groupOf({7, 1}));
    CHECK(!chunks.addGroup({{6, 1}, {7, 2}}));  // overlaps the first
    CHECK(!chunks.addGroup({}));                 // empty
    const int side = chunks.getMaxGroupSide();
    CHECK(!chunks.addGroup({{20, 0}, {20 + side, 0}})); // too wide
    CHECK(chunks.addGroup({{20, 0}, {20 + side - 1, 0}}));
    CHECK(chunks.groupCount() == 2);
    chunks.reset(1, {0, 0});
    CHECK(chunks.groupCount() == 0);
}

TEST(a_group_touching_the_load_ring_loads_whole) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    // the load ring of a view at (0, 0) reaches x = 2; the group goes on to x = 4
    CHECK(chunks.addGroup({{2, 0}, {4, 1}}));
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK(chunks.stateOf({4, 1}) == ChunkState::Loaded);
    CHECK(chunks.stateOf({3, 0}) == ChunkState::Loaded);
    CHECK(!chunks.stateOf({3, 2})); // next to the group, but not in it
    CHECK(chunks.size() == 25 + 4);
}

TEST(a_group_touching_the_active_ring_is_active_whole) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    CHECK(chunks.addGroup({{1, 0}, {3, 0}}));
    Filler filler{ecs, chunks};
    // budget 0: only what is active is filled, and the whole group is
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0);
    CHECK(chunks.stateOf({3, 0}) == ChunkState::Active);
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Active);
    CHECK(chunks.stateOf({2, 1}) == ChunkState::Queued);
    const auto far = aliveIn(ecs, chunks, {3, 0});
    CHECK(far.size() == 1 && !ecs.hasComponent<engine::spatial::Dormant>(far.front()));
    // the active area the spatial index covers takes the group in
    CHECK((chunks.activeSpan() == ChunkRange{{-1, -1}, {3, 1}}));

    // one chunk left: (1, 0) leaves the active ring, and the group goes to sleep together
    chunks.update(ecs, viewAt(-1, 0), filler.hooks(), 100);
    CHECK(chunks.stateOf({1, 0}) == ChunkState::Loaded);
    CHECK(chunks.stateOf({3, 0}) == ChunkState::Loaded);
    CHECK(ecs.hasComponent<engine::spatial::Dormant>(far.front()));
    CHECK((chunks.activeSpan() == ChunkRange{{-2, -1}, {0, 1}}));
}

TEST(a_group_unloads_only_when_all_of_it_is_past_the_unload_ring) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    CHECK(chunks.addGroup({{-1, 0}, {2, 0}}));
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    // the unload ring of a view at (-4, 0) reaches x = -1: (-1, 0) keeps the whole group
    chunks.update(ecs, viewAt(-4, 0), filler.hooks(), 100);
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Loaded);
    CHECK(!chunks.stateOf({2, 1})); // not in the group: gone
    chunks.update(ecs, viewAt(-5, 0), filler.hooks(), 100);
    CHECK(!chunks.stateOf({-1, 0}) && !chunks.stateOf({2, 0}));
    CHECK(chunks.store().contains({-1, 0}) && chunks.store().contains({2, 0}));
}

TEST(a_group_is_generated_together_nearest_edge_first) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    CHECK(chunks.addGroup({{2, 0}, {3, 0}}));
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0); // the active ring only
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 2);
    // (3, 0) is out past the load ring, but it is taken along with (2, 0), the group's
    // nearest chunk, before chunks of the load ring that are further than that
    CHECK(chunks.stateOf({2, 0}) == ChunkState::Loaded);
    CHECK(chunks.stateOf({3, 0}) == ChunkState::Loaded);
}

TEST(a_loaded_chunk_takes_what_lands_in_it_as_a_member) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0); // (2, 0) stays queued
    const auto piece = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(piece).setPosition(middleOf({1, 0}));
    CHECK(chunks.addMember(ecs, piece));
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(piece).home == ChunkCoord{1, 0}));
    CHECK(!chunks.addMember(ecs, piece)); // a member already
    CHECK(chunks.memberCount(ecs, {1, 0}) == 2);

    const auto early = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(early).setPosition(middleOf({2, 0}));
    CHECK(!chunks.addMember(ecs, early)); // not filled yet
    const auto far = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(far).setPosition(middleOf({9, 0}));
    CHECK(!chunks.addMember(ecs, far));   // not loaded at all

    // stored and restored with the chunk
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK(ecs.hasComponent<engine::ecs::Transform>(piece));
    CHECK((ecs.getComponent<engine::spatial::ChunkMember>(piece).home == ChunkCoord{1, 0}));
}

TEST(a_saved_run_keeps_every_filled_chunk_as_recipes) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(5, {0, 0});
    int made = 0;
    Filler filler{ecs, chunks};
    filler.keptWhole = true; // kept whole in memory, saved on disk
    useKindRecipes(filler, made);
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto filledAround = filler.filled.size();
    // further on: the first chunks are stored, their entities whole
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    const auto stored = chunks.store().wholeEntityCount();
    CHECK(stored == filledAround);

    // on disk whatever has a Recipe is saved, whole ones included
    std::size_t skipped = 99;
    const auto records = chunks.exportChunks(ecs, {}, &skipped);
    CHECK(skipped == 0);
    CHECK(records.size() == filler.filled.size());
    for (const auto& record : records) CHECK(record.entities.size() == 1);
    // and the map is as it was: still stored whole
    CHECK(chunks.store().wholeEntityCount() == stored);

    // a run read back: those chunks come from their recipes, the rest are generated
    engine::ecs::ECS other;
    engine::spatial::ChunkMap again{engine::spatial::ChunkGrid(Size)};
    int remade = 0;
    again.importChunks(5, {0, 0}, records);
    CHECK(again.store().chunkCount() == records.size());
    Filler fresh{other, again};
    useKindRecipes(fresh, remade);
    again.update(other, viewAt(0, 0), fresh.hooks(), 100);
    CHECK(fresh.filled.empty());
    CHECK(static_cast<std::size_t>(remade) == filledAround);
    const auto back = aliveIn(other, again, {0, 0});
    CHECK(back.size() == 1 && other.getComponent<Kind>(back[0]).value == 3);
    again.update(other, viewAt(-20, 0), fresh.hooks(), 100);
    CHECK(fresh.filled.size() == filledAround);
}

TEST(an_entity_destroyed_while_stored_is_left_out_of_a_saved_run) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(5, {0, 0});
    Filler filler{ecs, chunks, 2};
    filler.keptWhole = true;
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto first = aliveIn(ecs, chunks, {1, 0});
    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    const auto stored = chunks.store().wholeEntityCount();
    const auto bytes = chunks.store().byteCount();
    ecs.destroyEntity(first[0]);

    std::size_t skipped = 99;
    const auto records = chunks.exportChunks(ecs, {}, &skipped);
    CHECK(skipped == 0);
    const auto record = std::ranges::find(records, ChunkCoord{1, 0}, &engine::spatial::ChunkRecord::coord);
    CHECK(record != records.end() && record->entities.size() == 1);
    // and it is forgotten, so the counts stay right
    CHECK(chunks.store().wholeEntityCount() == stored - 1);
    CHECK(chunks.store().byteCount() < bytes);
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK((aliveIn(ecs, chunks, {1, 0}) == std::vector{first[1]}));
    CHECK(chunks.store().wholeEntityCount() == 25 * 2); // the chunks around (20, 0), now stored
}

TEST(what_is_on_its_way_out_is_kept_whole_and_never_saved) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(5, {0, 0});
    int made = 0;
    Filler filler{ecs, chunks, 2};
    useKindRecipes(filler, made);
    // a Kind below 0 is dead, say
    filler.leaving = [](engine::ecs::ECS& entities, const engine::ecs::Entity entity) {
        const auto* kind = entities.tryGetComponent<Kind>(entity);
        return kind && kind->value < 0;
    };
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    const auto first = aliveIn(ecs, chunks, {1, 0});
    giveRecipe(ecs, first[0], -1); // dying
    giveRecipe(ecs, first[1], 4);  // alive
    std::size_t skipped = 0;
    const auto records = chunks.exportChunks(ecs, filler.leaving, &skipped);
    const auto record = std::ranges::find(records, ChunkCoord{1, 0}, &engine::spatial::ChunkRecord::coord);
    CHECK(record != records.end() && record->entities.size() == 1 && skipped > 0);

    chunks.update(ecs, viewAt(20, 0), filler.hooks(), 100);
    CHECK(ecs.isEntityAlive(first[0]));  // whole, to be removed as it is
    CHECK(!ecs.isEntityAlive(first[1])); // saved
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    CHECK(made == 1);
}

TEST(a_saved_run_keeps_what_lies_in_a_chunk_without_being_a_member) {
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(5, {0, 0});
    Filler filler{ecs, chunks};
    filler.keptWhole = true;
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 100);
    // made by a script, say: a Recipe, but no chunk's member
    const auto loose = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(loose).setPosition({1.25f * Size, 0.5f * Size});
    giveRecipe(ecs, loose, 5);
    // out where no chunk was filled: nothing to put it in
    const auto far = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(far).setPosition({500.f * Size, 0.f});
    giveRecipe(ecs, far, 6);
    // without a Recipe and loose (a shot): not the chunks' at all
    ecs.addComponent<engine::ecs::Transform>(ecs.createEntity()).setPosition({1.5f * Size, 0.5f * Size});

    std::size_t skipped = 0;
    const auto records = chunks.exportChunks(ecs, {}, &skipped);
    CHECK(skipped == 1);
    const auto record = std::ranges::find(records, ChunkCoord{1, 0}, &engine::spatial::ChunkRecord::coord);
    CHECK(record != records.end() && record->entities.size() == 2);
    if (record != records.end()) {
        const auto five = std::ranges::count_if(record->entities, [](const engine::saves::SavedEntity& saved) {
            const auto kind = engine::saves::savedComponent<Kind>(saved);
            return kind && kind->value == 5;
        });
        CHECK(five == 1);
    }
    CHECK(!ecs.hasComponent<engine::spatial::ChunkMember>(loose)); // changes nothing
}

TEST(a_saved_entity_keeps_its_saved_components_and_nothing_else) {
    engine::ecs::ECS ecs;
    const auto entity = ecs.createEntity();
    CHECK(!engine::saves::saveEntity(ecs, entity)); // no Recipe: nothing makes it again
    ecs.addComponent<engine::ecs::Transform>(entity).setPosition({3.f, 4.f});
    giveRecipe(ecs, entity, 9);
    const auto saved = engine::saves::saveEntity(ecs, entity);
    CHECK(saved && saved->recipe.kind == "kind");
    CHECK(saved && saved->components.contains("Transform") && saved->components.contains("Kind"));
    CHECK(saved && !saved->components.contains("Recipe")); // the recipe is kept apart
    CHECK(saved && engine::saves::savedComponent<Kind>(*saved)->value == 9);

    // through JSON and back, onto a new entity
    const auto json = engine::saves::encode(*saved);
    const auto back = engine::saves::decode<engine::saves::SavedEntity>(json);
    const auto made = ecs.createEntity();
    ecs.addComponent<engine::ecs::Transform>(made);
    engine::saves::loadComponents(ecs, made, back.components);
    CHECK(ecs.getComponent<engine::ecs::Transform>(made).getPosition() == sf::Vector2f(3.f, 4.f));
    CHECK(ecs.hasComponent<Kind>(made) && ecs.getComponent<Kind>(made).value == 9);
}

TEST(a_chunk_map_puts_its_rings_in_order) {
    using engine::spatial::ChunkRings;
    CHECK((ChunkRings{}.ordered() == ChunkRings{}));
    CHECK((ChunkRings{.active = 2, .load = 1, .unload = 0}.ordered() == ChunkRings{.active = 2, .load = 2, .unload = 2}));
    CHECK((ChunkRings{.active = -1, .load = -3, .unload = 4}.ordered() == ChunkRings{.active = 0, .load = 0, .unload = 4}));

    // a load ring inside the active ring loads no more than the active ring, and the unload
    // ring is never inside the load ring
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size), {.rings = {.active = 2, .load = 1, .unload = 0}}};
    CHECK((chunks.getRings() == ChunkRings{.active = 2, .load = 2, .unload = 2}));
    chunks.reset(1, {0, 0});
    Filler filler{ecs, chunks};
    chunks.update(ecs, viewAt(0, 0), filler.hooks(), 0);
    CHECK(chunks.size() == 25);
    CHECK(chunks.count(ChunkState::Active) == 25);
    CHECK((chunks.unloadRing() == ChunkRange{{-2, -2}, {2, 2}}));
}

TEST(a_chunk_map_takes_its_group_size) {
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size), {.maxGroupSide = 2}};
    chunks.reset(1, {0, 0});
    CHECK(chunks.getMaxGroupSide() == 2);
    CHECK(!chunks.addGroup({{0, 0}, {2, 0}}));
    CHECK(chunks.addGroup({{0, 0}, {1, 1}}));
}
