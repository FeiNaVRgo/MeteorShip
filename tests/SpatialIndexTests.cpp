#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <set>
#include <utility>
#include <vector>

#include "engine/Systems/Spatial/BroadPhase.h"
#include "engine/Systems/Spatial/SpatialIndex.h"

using namespace ms;
using engine::systems::ChunkCoord;
using engine::systems::ChunkRange;

TEST(chunk_coordinates_round_down_below_zero) {
    const engine::systems::ChunkGrid grid(100.f);
    CHECK((grid.coordOf({0.f, 0.f}) == ChunkCoord{0, 0}));
    CHECK((grid.coordOf({99.9f, 100.f}) == ChunkCoord{0, 1}));
    // truncation would put these in chunk 0
    CHECK((grid.coordOf({-0.5f, -100.f}) == ChunkCoord{-1, -1}));
    CHECK((grid.coordOf({-100.5f, 250.f}) == ChunkCoord{-2, 2}));
    CHECK((grid.boundsOf(ChunkCoord{-2, 1}) == sf::FloatRect({-200.f, 100.f}, {100.f, 100.f})));
    // a wild or NaN position still makes a usable coordinate
    const auto far = grid.coordOf({std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()});
    CHECK(far.x > 1000000 && far.y < -1000000);
}

TEST(chunk_range_of_a_rect_and_its_layout) {
    const engine::systems::ChunkGrid grid(100.f);
    const auto range = grid.rangeOf(sf::FloatRect({-150.f, 20.f}, {300.f, 100.f}));
    CHECK((range == ChunkRange{{-2, 0}, {1, 1}}));
    CHECK(range.width() == 4 && range.height() == 2 && range.count() == 8);
    CHECK((grid.boundsOf(range) == sf::FloatRect({-200.f, 0.f}, {400.f, 200.f})));
    std::vector<std::size_t> order;
    range.forEach([&](const ChunkCoord chunk) { order.push_back(range.indexOf(chunk)); });
    CHECK((order == std::vector<std::size_t>{0, 1, 2, 3, 4, 5, 6, 7}));
    CHECK(range.grown(1).count() == 6 * 4);
    CHECK(range.overlap(ChunkRange{{5, 5}, {6, 6}}).empty());
    CHECK(ChunkRange{}.empty() && ChunkRange{}.count() == 0);
}

TEST(spatial_index_only_indexes_active_chunks) {
    engine::systems::SpatialIndex index(100.f);
    index.activate(ChunkRange{{0, 0}, {2, 1}});
    CHECK(index.activeCount() == 6);
    CHECK((index.activeBounds() == sf::FloatRect({0.f, 0.f}, {300.f, 200.f})));
    CHECK(index.isActive({2, 1}) && !index.isActive({3, 1}) && !index.isActive({-1, 0}));

    index.insertNew(engine::ecs::makeEntity(1, 0), sf::FloatRect({50.f, 50.f}, {10.f, 10.f}));
    index.insertNew(engine::ecs::makeEntity(2, 0), sf::FloatRect({500.f, 50.f}, {10.f, 10.f})); // no active chunk there
    CHECK(index.queryAll().size() == 1);
    CHECK(index.query(sf::FloatRect({400.f, 0.f}, {200.f, 200.f})).empty());
    // a query from far outside the active chunks finds nothing and doesn't crash
    CHECK(index.query(sf::FloatRect({-1e9f, -1e9f}, {10.f, 10.f})).empty());
}

TEST(spatial_index_returns_a_border_crossing_entity_once) {
    engine::systems::SpatialIndex index(100.f);
    index.activate(ChunkRange{{-1, -1}, {0, 0}});
    // the corner of four chunks
    const auto entity = engine::ecs::makeEntity(7, 0);
    index.insertNew(entity, sf::FloatRect({-10.f, -10.f}, {20.f, 20.f}));
    const auto found = index.query(sf::FloatRect({-50.f, -50.f}, {100.f, 100.f}));
    CHECK(found.size() == 1 && !found.empty() && found.front() == entity);
    CHECK(index.query(30.f, {0.f, 0.f}).size() == 1);
    CHECK(index.queryAll().size() == 1);
    int chunksHoldingIt = 0;
    index.forEachChunk([&](ChunkCoord, const engine::systems::Quadtree& tree) { chunksHoldingIt += !tree.queryAll().empty(); });
    CHECK(chunksHoldingIt == 4);

    index.remove(entity);
    CHECK(index.queryAll().empty());
    index.insert(entity, sf::FloatRect({20.f, 20.f}, {5.f, 5.f}));
    CHECK(index.query(sf::FloatRect({-50.f, -50.f}, {40.f, 40.f})).empty());
    CHECK(index.query(sf::FloatRect({0.f, 0.f}, {50.f, 50.f})).size() == 1);
}

TEST(spatial_index_broad_phase_pairs_across_chunks) {
    engine::systems::SpatialIndex index(100.f);
    index.activate(ChunkRange{{0, 0}, {1, 0}});
    struct Item {
        engine::ecs::Entity entity;
        sf::FloatRect bounds;
    };
    // two boxes overlapping each other across the border at x = 100
    const std::vector<Item> items{{engine::ecs::makeEntity(1, 0), {{90.f, 10.f}, {20.f, 20.f}}},
                                  {engine::ecs::makeEntity(2, 0), {{95.f, 15.f}, {20.f, 20.f}}}};
    for (const auto& item : items) index.insertNew(item.entity, item.bounds);
    std::vector<engine::ecs::Entity> scratch;
    std::vector<engine::systems::EntityPair> pairs;
    engine::systems::overlappingPairs(index, items, [](engine::ecs::Entity) { return true; }, scratch, pairs);
    CHECK(pairs.size() == 1);
}

// The active chunks move around and change in number (the window resized) between
// rebuilds, with entities anywhere, also at negative coordinates and on borders; every
// query must match a brute-force scan of what lies inside the active chunks.
TEST(spatial_index_matches_brute_force_as_the_active_chunks_move) {
    std::mt19937 random(11);
    std::uniform_real_distribution<float> anywhere(-1500.f, 1500.f), size(1.f, 300.f);
    std::uniform_int_distribution<int> corner(-6, 3), span(0, 4);
    engine::systems::SpatialIndex index(256.f);
    int mismatches = 0;
    for (int round = 0; round < 60; ++round) {
        const ChunkCoord min{corner(random), corner(random)};
        index.activate(ChunkRange{min, {min.x + span(random), min.y + span(random)}});
        const auto active = index.activeBounds();
        std::vector<std::pair<engine::ecs::Entity, sf::FloatRect>> all;
        const int count = 1 + static_cast<int>(random() % 300);
        for (int i = 0; i < count; ++i) {
            const sf::FloatRect bounds({anywhere(random), anywhere(random)}, {size(random), size(random)});
            const auto entity = engine::ecs::makeEntity(static_cast<std::uint32_t>(i), 0);
            all.emplace_back(entity, bounds);
            index.insertNew(entity, bounds);
        }
        for (int query = 0; query < 20; ++query) {
            const sf::FloatRect box({anywhere(random), anywhere(random)}, {size(random), size(random)});
            std::set<engine::ecs::Entity> expected;
            for (const auto& [entity, bounds] : all) {
                // indexed only where it lies in an active chunk, so the overlap must reach one
                const auto overlap = bounds.findIntersection(box);
                if (overlap && overlap->findIntersection(active)) expected.insert(entity);
            }
            const auto found = index.query(box);
            if (std::set<engine::ecs::Entity>(found.begin(), found.end()) != expected || found.size() != expected.size()) {
                ++mismatches;
            }
        }
    }
    CHECK(mismatches == 0);
}
