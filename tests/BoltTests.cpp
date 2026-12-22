// Lightning as it is drawn (game/Drawing/Bolt.h): that it runs from one point to the other, goes by
// itself, and leaves the game's random numbers alone.

#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <vector>

#include "BareWorld.h"
#include "engine/Core/Random.h"
#include "engine/ECS/Transform.h"
#include "engine/Graphics/Drawable.h"
#include "engine/Graphics/Light.h"
#include "game/Drawing/Bolt.h"
#include "game/Drawing/BoltSystem.h"

using namespace ms;

namespace {
    std::vector<sf::Vector2f> pointsOf(const sf::VertexArray& shape) {
        std::vector<sf::Vector2f> points;
        for (std::size_t i = 0; i < shape.getVertexCount(); ++i) points.push_back(shape[i].position);
        return points;
    }
}

TEST(a_bolt_runs_from_one_point_to_the_other) {
    const drawing::BoltLook look;
    const sf::Vector2f from{100.f, 40.f}, to{400.f, -160.f}, middle = (from + to) / 2.f;
    const auto points = pointsOf(drawing::boltShape(from, to, look, 7));
    CHECK(!points.empty() && points.size() % 3 == 0);
    const auto nearest = [&](const sf::Vector2f end) {
        float least = 1e9f;
        for (const auto point : points) least = std::min(least, (point + middle - end).length());
        return least;
    };
    CHECK(nearest(from) < look.width && nearest(to) < look.width);
    // it strays, but not far
    const auto along = (to - from).normalized();
    float furthest = 0.f;
    for (const auto point : points) furthest = std::max(furthest, std::abs(point.dot(along.perpendicular())));
    CHECK(furthest > look.width && furthest < 20.f);
    // the same way is the same line, another one isn't
    CHECK(pointsOf(drawing::boltShape(from, to, look, 7)) == points && pointsOf(drawing::boltShape(from, to, look, 8)) != points);
    CHECK(drawing::boltShape(from, from, look, 7).getVertexCount() == 0);
}

TEST(a_bolt_is_gone_in_a_moment_and_changes_nothing) {
    test::BareWorld bare;
    bare.world.registerSystem<drawing::BoltSystem>();
    const auto dice = [] {
        std::ostringstream text;
        text << engine::core::random().engine();
        return text.str();
    };
    const auto before = dice();
    CHECK(drawing::spawnBolt(bare.world, {5.f, 5.f}, {5.f, 5.f}) == engine::ecs::NullEntity);
    const auto bolt = drawing::spawnBolt(bare.world, {0.f, 0.f}, {200.f, 0.f});
    CHECK(bare.ecs.isEntityAlive(bolt) && bare.ecs.getComponent<engine::ecs::Transform>(bolt).getPosition() == sf::Vector2f(100.f, 0.f));
    const auto first = pointsOf(*bare.ecs.getComponent<engine::graphics::Drawable>(bolt).vertices);
    bare.ecs.update(0.06f);
    CHECK(bare.ecs.isEntityAlive(bolt));
    CHECK(pointsOf(*bare.ecs.getComponent<engine::graphics::Drawable>(bolt).vertices) != first); // it flickers
    bare.ecs.update(0.2f);
    CHECK(!bare.ecs.isEntityAlive(bolt));
    CHECK(dice() == before);
}
