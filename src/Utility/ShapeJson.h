#ifndef METEORSHIP_SHAPE_JSON_H
#define METEORSHIP_SHAPE_JSON_H

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "Systems/Physics/CollisionGeometry.h"

// Collision outlines and hitboxes read from ship and enemy JSON (L4).
// Coordinates are pixels relative to the sprite's centre, before rotation; -y is the nose.
//   "collision_shape": [[0, -16], [2, -15], ...]    a simple polygon, in order around the edge
//   "hitboxes": [{ "x": -4, "y": -16, "w": 8, "h": 32 }, ...]   x, y = top-left corner
// A missing key means "use the sprite's rectangle".
namespace ms::utility::shape_json {
    namespace detail {
        inline float number(const boost::json::value& value, const std::string& field, const std::string& where) {
            if (!value.is_number()) throw std::runtime_error("'" + field + "' must be a number in " + where);
            const auto result = static_cast<float>(value.to_number<double>());
            if (!std::isfinite(result)) throw std::runtime_error("'" + field + "' must be finite in " + where);
            return result;
        }
    }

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
    inline std::vector<sf::Vector2f> readCollisionShape(const boost::json::object& object, const std::string& where) {
        const auto* value = object.if_contains("collision_shape");
        if (!value) return {};
        if (!value->is_array()) throw std::runtime_error("'collision_shape' must be an array of [x, y] in " + where);
        std::vector<sf::Vector2f> points;
        points.reserve(value->as_array().size());
        for (const auto& point : value->as_array()) {
            if (!point.is_array() || point.as_array().size() != 2) {
                throw std::runtime_error("each 'collision_shape' point must be [x, y] in " + where);
            }
            points.emplace_back(detail::number(point.as_array()[0], "collision_shape[].x", where),
                                detail::number(point.as_array()[1], "collision_shape[].y", where));
        }
        if (points.size() < 3) throw std::runtime_error("'collision_shape' needs at least 3 points in " + where);
        // the same triangulation the collision system uses, so a shape that loads also collides
        if (systems::collision_geometry::triangulate(points).empty()) {
            throw std::runtime_error("'collision_shape' must be a simple polygon (no crossing edges, "
                                     "not all in a line) in " + where);
        }
        return points;
    }

    // "hitboxes", or an empty vector when the key is missing
    inline std::vector<sf::FloatRect> readHitboxes(const boost::json::object& object, const std::string& where) {
        const auto* value = object.if_contains("hitboxes");
        if (!value) return {};
        if (!value->is_array()) throw std::runtime_error("'hitboxes' must be an array in " + where);
        std::vector<sf::FloatRect> rectangles;
        rectangles.reserve(value->as_array().size());
        for (const auto& entry : value->as_array()) {
            if (!entry.is_object()) {
                throw std::runtime_error("each hitbox must be { \"x\", \"y\", \"w\", \"h\" } in " + where);
            }
            const auto& box = entry.as_object();
            const auto field = [&box, &where](const char* key) {
                const auto* field = box.if_contains(key);
                if (!field) throw std::runtime_error(std::string("hitbox is missing '") + key + "' in " + where);
                return detail::number(*field, std::string("hitboxes[].") + key, where);
            };
            const sf::FloatRect rectangle({field("x"), field("y")}, {field("w"), field("h")});
            if (rectangle.size.x <= 0.f || rectangle.size.y <= 0.f) {
                throw std::runtime_error("hitbox 'w' and 'h' must be greater than zero in " + where);
            }
            rectangles.push_back(rectangle);
        }
        if (rectangles.empty()) throw std::runtime_error("'hitboxes' must not be empty in " + where);
        return rectangles;
    }
}

#endif // METEORSHIP_SHAPE_JSON_H
