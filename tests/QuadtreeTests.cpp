#include "TestFramework.h"

#include <algorithm>

#include "Systems/SpatialHashing/Quadtree.h"

using namespace ms;

TEST(quadtree_finds_what_was_inserted) {
    systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    tree.insert(ecs::makeEntity(1, 0), sf::FloatRect({100.f, 100.f}, {10.f, 10.f}));
    tree.insert(ecs::makeEntity(2, 0), sf::FloatRect({800.f, 800.f}, {10.f, 10.f}));
    const auto near = tree.query(sf::FloatRect({90.f, 90.f}, {40.f, 40.f}));
    CHECK(near.size() == 1);
    CHECK(!near.empty() && ecs::indexOf(near.front()) == 1);
    CHECK(tree.queryAll().size() == 2);
    CHECK(tree.nodeCount() >= 1);
}

TEST(quadtree_radius_query_is_a_circle) {
    systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    // inside the query square but outside the circle (corner)
    tree.insert(ecs::makeEntity(1, 0), sf::FloatRect({190.f, 190.f}, {4.f, 4.f}));
    // inside the circle
    tree.insert(ecs::makeEntity(2, 0), sf::FloatRect({140.f, 100.f}, {4.f, 4.f}));
    const auto found = tree.query(100.f, sf::Vector2f(100.f, 100.f));
    CHECK(std::ranges::any_of(found, [](auto e) { return ecs::indexOf(e) == 2; }));
    CHECK(std::ranges::none_of(found, [](auto e) { return ecs::indexOf(e) == 1; }));
}

TEST(quadtree_remove_forgets_the_entity) {
    systems::Quadtree tree(sf::FloatRect({0.f, 0.f}, {1000.f, 1000.f}));
    const auto entity = ecs::makeEntity(3, 0);
    tree.insert(entity, sf::FloatRect({500.f, 500.f}, {10.f, 10.f}));
    tree.remove(entity);
    CHECK(tree.queryAll().empty());
}
