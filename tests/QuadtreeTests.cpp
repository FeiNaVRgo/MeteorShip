#include "TestFramework.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <set>
#include <utility>
#include <vector>

#include "engine/Systems/Spatial/Quadtree.h"

using namespace ms;

TEST(quadtree_finds_what_was_inserted) {
    engine::systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    tree.insert(engine::ecs::makeEntity(1, 0), sf::FloatRect({100.f, 100.f}, {10.f, 10.f}));
    tree.insert(engine::ecs::makeEntity(2, 0), sf::FloatRect({800.f, 800.f}, {10.f, 10.f}));
    const auto near = tree.query(sf::FloatRect({90.f, 90.f}, {40.f, 40.f}));
    CHECK(near.size() == 1);
    CHECK(!near.empty() && engine::ecs::indexOf(near.front()) == 1);
    CHECK(tree.queryAll().size() == 2);
    CHECK(tree.nodeCount() >= 1);
}

TEST(quadtree_radius_query_is_a_circle) {
    engine::systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    // inside the query square but outside the circle (corner)
    tree.insert(engine::ecs::makeEntity(1, 0), sf::FloatRect({190.f, 190.f}, {4.f, 4.f}));
    // inside the circle
    tree.insert(engine::ecs::makeEntity(2, 0), sf::FloatRect({140.f, 100.f}, {4.f, 4.f}));
    const auto found = tree.query(100.f, sf::Vector2f(100.f, 100.f));
    CHECK(std::ranges::any_of(found, [](auto e) { return engine::ecs::indexOf(e) == 2; }));
    CHECK(std::ranges::none_of(found, [](auto e) { return engine::ecs::indexOf(e) == 1; }));
}

TEST(quadtree_remove_forgets_the_entity) {
    engine::systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    const auto entity = engine::ecs::makeEntity(3, 0);
    tree.insert(entity, sf::FloatRect({500.f, 500.f}, {10.f, 10.f}));
    tree.remove(entity);
    CHECK(tree.queryAll().empty());
}

// The tree reuses its node pool on every reset(); rebuild it many times with random
// boxes and compare each query with a brute-force scan.
TEST(quadtree_matches_brute_force_across_rebuilds) {
    std::mt19937 random(7);
    std::uniform_real_distribution<float> anywhere(-100.f, 1100.f), inside(0.f, 900.f), size(1.f, 80.f);
    const sf::FloatRect worldBounds({0.f, 0.f}, {1000.f, 1000.f});
    engine::systems::Quadtree tree(worldBounds);
    int mismatches = 0;
    for (int round = 0; round < 40; ++round) {
        tree.reset(worldBounds);
        std::vector<std::pair<engine::ecs::Entity, sf::FloatRect>> all;
        const int count = 1 + static_cast<int>(random() % 200);
        for (int i = 0; i < count; ++i) {
            const sf::FloatRect bounds({anywhere(random), anywhere(random)}, {size(random), size(random)});
            const auto entity = engine::ecs::makeEntity(static_cast<std::uint32_t>(i), 0);
            all.emplace_back(entity, bounds);
            tree.insertNew(entity, bounds);
        }
        // the slow path too: removing (which can join nodes) and moving
        for (int i = 0; i < count / 4; ++i) {
            auto& [entity, bounds] = all[random() % all.size()];
            if (random() % 2) {
                tree.remove(entity);
                bounds = sf::FloatRect({-5000.f, -5000.f}, {1.f, 1.f});
            } else {
                bounds = sf::FloatRect({anywhere(random), anywhere(random)}, {size(random), size(random)});
                tree.insert(entity, bounds);
            }
        }
        for (int query = 0; query < 20; ++query) {
            const sf::FloatRect box({inside(random), inside(random)}, {size(random), size(random)});
            std::set<engine::ecs::Entity> expected;
            for (const auto& [entity, bounds] : all) {
                if (bounds.findIntersection(box)) expected.insert(entity);
            }
            const auto found = tree.query(box);
            if (std::set<engine::ecs::Entity>(found.begin(), found.end()) != expected || found.size() != expected.size()) {
                ++mismatches;
            }
        }
        std::set<engine::ecs::Entity> indexed;
        for (const auto& [entity, bounds] : all) {
            if (bounds.findIntersection(worldBounds)) indexed.insert(entity);
        }
        const auto everything = tree.queryAll();
        if (std::set<engine::ecs::Entity>(everything.begin(), everything.end()) != indexed ||
            everything.size() != indexed.size()) {
            ++mismatches;
        }
    }
    CHECK(mismatches == 0);
}

TEST(quadtree_query_into_appends_without_repeats) {
    engine::systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    // straddles the centre, so it sits in several leaves once the root splits
    const auto big = engine::ecs::makeEntity(100, 0);
    tree.insert(big, sf::FloatRect({400.f, 400.f}, {200.f, 200.f}));
    for (std::uint32_t i = 0; i < 20; ++i) {
        tree.insert(engine::ecs::makeEntity(i, 0), sf::FloatRect({10.f + 40.f * static_cast<float>(i), 10.f}, {5.f, 5.f}));
    }
    std::vector<engine::ecs::Entity> found{engine::ecs::makeEntity(999, 0)};
    tree.queryInto(sf::FloatRect({300.f, 300.f}, {400.f, 400.f}), found);
    CHECK(found.size() == 2);
    CHECK(found.front() == engine::ecs::makeEntity(999, 0));
    CHECK(std::ranges::count(found, big) == 1);
}
