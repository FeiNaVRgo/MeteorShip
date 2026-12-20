#ifndef METEORSHIP_SHAPE_JSON_H
#define METEORSHIP_SHAPE_JSON_H

// Collision outlines and hitboxes read from ship and enemy JSON (L4), or from the shape they
// share (assets/shapes/<name>.json, the same two keys).
// Coordinates are pixels relative to the sprite's centre, before rotation; -y is the nose.
//   "collision_shape": [[0, -16], [2, -15], ...]    a simple polygon, in order around the edge
//   "hitboxes": [{ "x": -4, "y": -16, "w": 8, "h": 32 }, ...]   x, y = top-left corner
//   "shape": "jet_fighter"      those of that shape; a key the file gives itself replaces the shape's
// A missing key means "use the sprite's rectangle".

#include <filesystem>
#include <string>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Physics/CollisionGeometry.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"

namespace ms::engine::files::json {
    // { "x", "y", "w", "h" }, w and h above zero
    template<>
    struct Decoder<sf::FloatRect> {
        static sf::FloatRect decode(const engine::files::json::Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_object()) engine::files::json::wrongType(field, "{ \"x\", \"y\", \"w\", \"h\" }", where);
            const engine::files::json::Reader box(value.as_object(), std::string(where));
            const sf::FloatRect rectangle({box.required<float>("x"), box.required<float>("y")},
                                          {box.required<float>("w"), box.required<float>("h")});
            if (rectangle.size.x <= 0.f || rectangle.size.y <= 0.f) {
                box.fail("hitbox 'w' and 'h' must be greater than zero");
            }
            return rectangle;
        }
    };
}

namespace ms::content::shape_json {
    // the sprite's rectangle as an outline, for entities without "collision_shape"
    inline std::vector<sf::Vector2f> rectangleOutline(const sf::Vector2f size) {
        const auto half = size / 2.f;
        return {{-half.x, -half.y}, {half.x, -half.y}, {half.x, half.y}, {-half.x, half.y}};
    }

    // the sprite's rectangle as one hitbox, for entities without "hitboxes"
    inline std::vector<sf::FloatRect> rectangleHitboxes(const sf::Vector2f size) {
        return {sf::FloatRect(-size / 2.f, size)};
    }

    // "collision_shape", or an empty vector when the key is missing
    inline std::vector<sf::Vector2f> readCollisionShape(const engine::files::json::Object& object, const std::string& where) {
        const engine::files::json::Reader reader(object, where);
        auto points = reader.get<std::vector<sf::Vector2f>>("collision_shape", {});
        if (!reader.has("collision_shape")) return points;
        if (points.size() < 3) reader.fail("'collision_shape' needs at least 3 points");
        // the same triangulation the collision system uses, so a shape that loads also collides
        if (engine::physics::collision_geometry::triangulate(points).empty()) {
            reader.fail("'collision_shape' must be a simple polygon (no crossing edges, not all in a line)");
        }
        return points;
    }

    // "hitboxes", or an empty vector when the key is missing
    inline std::vector<sf::FloatRect> readHitboxes(const engine::files::json::Object& object, const std::string& where) {
        const engine::files::json::Reader reader(object, where);
        auto rectangles = reader.get<std::vector<sf::FloatRect>>("hitboxes", {});
        if (reader.has("hitboxes") && rectangles.empty()) reader.fail("'hitboxes' must not be empty");
        return rectangles;
    }

    struct Shape {
        std::vector<sf::Vector2f> outline;   // empty: the sprite's rectangle
        std::vector<sf::FloatRect> hitboxes; // empty: the sprite's rectangle
    };

    // a file's own outline and hitboxes, over those of the "shape" it names
    inline Shape readShape(const engine::files::json::Reader& reader) {
        Shape shape{.outline = readCollisionShape(reader.object(), reader.where()), .hitboxes = readHitboxes(reader.object(), reader.where())};
        if (const auto name = reader.optional<std::string>("shape")) {
            const auto path = engine::files::modDataPath("assets/shapes/" + *name + ".json");
            if (!std::filesystem::is_regular_file(path)) reader.fail("unknown shape '" + *name + "' (assets/shapes)");
            const auto shared = engine::files::json::readObjectFile(path, "shape");
            if (!reader.has("collision_shape")) shape.outline = readCollisionShape(shared, path.string());
            if (!reader.has("hitboxes")) shape.hitboxes = readHitboxes(shared, path.string());
        }
        return shape;
    }
}

#endif // METEORSHIP_SHAPE_JSON_H
