#include <boost/json.hpp>
#include <stdexcept>
#include <string>

#include "TestFramework.h"
#include "game/Content/ShapeJson.h"

namespace shape_json = ms::content::shape_json;

namespace {
    boost::json::object parse(const std::string& text) {
        return boost::json::parse(text).as_object();
    }

    bool throws(const std::string& text) {
        try {
            const auto object = parse(text);
            (void)shape_json::readCollisionShape(object, "test.json");
            (void)shape_json::readHitboxes(object, "test.json");
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    }
}

TEST(shape_json_reads_outline_and_hitboxes) {
    const auto object = parse(R"({
        "collision_shape": [[0, -16], [14, 14], [-14, 14.5]],
        "hitboxes": [{ "x": -4, "y": -16, "w": 8, "h": 32 }]
    })");
    const auto outline = shape_json::readCollisionShape(object, "test.json");
    CHECK(outline.size() == 3);
    CHECK(outline[0] == sf::Vector2f(0.f, -16.f));
    CHECK(outline[2] == sf::Vector2f(-14.f, 14.5f));
    const auto boxes = shape_json::readHitboxes(object, "test.json");
    CHECK(boxes.size() == 1);
    CHECK(boxes[0].position == sf::Vector2f(-4.f, -16.f));
    CHECK(boxes[0].size == sf::Vector2f(8.f, 32.f));
}

TEST(shape_json_missing_keys_mean_sprite_rectangle) {
    const auto object = parse(R"({ "id": "plain" })");
    CHECK(shape_json::readCollisionShape(object, "test.json").empty());
    CHECK(shape_json::readHitboxes(object, "test.json").empty());
    const auto outline = shape_json::rectangleOutline({32.f, 20.f});
    CHECK(outline.size() == 4);
    CHECK(outline[0] == sf::Vector2f(-16.f, -10.f));
    CHECK(outline[2] == sf::Vector2f(16.f, 10.f));
    const auto boxes = shape_json::rectangleHitboxes({32.f, 20.f});
    CHECK(boxes.size() == 1);
    CHECK(boxes[0].position == sf::Vector2f(-16.f, -10.f));
}

TEST(shape_json_rejects_bad_shapes) {
    CHECK(throws(R"({ "collision_shape": [[0, 0], [1, 1]] })"));                  // too few points
    CHECK(throws(R"({ "collision_shape": [[0, 0], [1, 1], [2, 2]] })"));          // all in a line
    CHECK(throws(R"({ "collision_shape": [[0, 0], [4, 4], [4, 0], [0, 4]] })"));  // edges cross
    CHECK(throws(R"({ "collision_shape": [[0, 0, 1], [4, 0], [0, 4]] })"));       // not [x, y]
    CHECK(throws(R"({ "collision_shape": "square" })"));
    CHECK(throws(R"({ "hitboxes": [{ "x": 0, "y": 0, "w": 0, "h": 4 }] })"));    // zero width
    CHECK(throws(R"({ "hitboxes": [{ "x": 0, "y": 0, "w": 4 }] })"));            // missing h
    CHECK(throws(R"({ "hitboxes": [] })"));
    CHECK(!throws(R"({ "collision_shape": [[0, 0], [4, 0], [4, 4], [0, 4]] })"));
}
