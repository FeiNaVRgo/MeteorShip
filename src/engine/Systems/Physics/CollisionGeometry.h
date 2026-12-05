#ifndef METEORSHIP_COLLISIONGEOMETRY_H
#define METEORSHIP_COLLISIONGEOMETRY_H

// Geometry for collisions: ear-clipping triangulation of outlines, the SAT test
// between convex shapes, and oriented boxes for hitboxes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/Components/Hitbox.h"
#include "engine/Components/Transform.h"

namespace ms::engine::systems::collision_geometry {
    using Polygon = std::vector<sf::Vector2f>;
    using Triangle = std::array<sf::Vector2f, 3>;

    struct Contact {
        sf::Vector2f normal;
        float penetration;
    };

    inline constexpr float Epsilon = 1e-6f;

    inline float signedArea(const std::span<const sf::Vector2f> polygon) {
        float area = 0.f;
        for (std::size_t i = 0; i < polygon.size(); ++i) area += polygon[i].cross(polygon[(i + 1) % polygon.size()]);
        return area / 2.f;
    }

    inline bool pointInTriangle(const sf::Vector2f point, const sf::Vector2f a, const sf::Vector2f b,
                                const sf::Vector2f c, const float orientation) {
        return orientation * (b - a).cross(point - a) >= -Epsilon &&
               orientation * (c - b).cross(point - b) >= -Epsilon &&
               orientation * (a - c).cross(point - c) >= -Epsilon;
    }

    namespace detail {
        // the outline without repeated points and without points in the middle of a straight edge
        inline Polygon simplified(const Polygon& polygon) {
            Polygon vertices;
            vertices.reserve(polygon.size());
            for (const auto point : polygon) {
                if (vertices.empty() || (point - vertices.back()).lengthSquared() > Epsilon * Epsilon) {
                    vertices.push_back(point);
                }
            }
            if (vertices.size() > 1 && (vertices.front() - vertices.back()).lengthSquared() <= Epsilon * Epsilon) {
                vertices.pop_back();
            }

            bool removed = true;
            while (removed && vertices.size() > 3) {
                removed = false;
                for (std::size_t i = 0; i < vertices.size(); ++i) {
                    const auto incoming = vertices[i] - vertices[(i + vertices.size() - 1) % vertices.size()];
                    const auto outgoing = vertices[(i + 1) % vertices.size()] - vertices[i];
                    if (std::abs(incoming.cross(outgoing)) <= Epsilon && incoming.dot(outgoing) >= 0.f) {
                        vertices.erase(vertices.begin() + static_cast<std::ptrdiff_t>(i));
                        removed = true;
                        break;
                    }
                }
            }
            return vertices;
        }
    }

    // Ear clipping. Empty when the outline is not a simple polygon (too few points,
    // all in a line, or crossing edges).
    inline std::vector<Triangle> triangulate(const Polygon& polygon) {
        const Polygon vertices = detail::simplified(polygon);
        if (vertices.size() < 3) return {};
        const float area = signedArea(vertices);
        if (std::abs(area) <= Epsilon) return {};

        const float orientation = area > 0.f ? 1.f : -1.f;
        std::vector<std::size_t> indices(vertices.size());
        for (std::size_t i = 0; i < indices.size(); ++i) indices[i] = i;

        std::vector<Triangle> triangles;
        triangles.reserve(vertices.size() - 2);
        while (indices.size() > 3) {
            bool clippedEar = false;
            for (std::size_t i = 0; i < indices.size(); ++i) {
                const auto previous = indices[(i + indices.size() - 1) % indices.size()];
                const auto current = indices[i];
                const auto next = indices[(i + 1) % indices.size()];
                const auto& a = vertices[previous];
                const auto& b = vertices[current];
                const auto& c = vertices[next];
                if (orientation * (b - a).cross(c - b) <= Epsilon) continue; // a reflex corner

                const bool containsVertex = std::ranges::any_of(indices, [&](const std::size_t candidate) {
                    return candidate != previous && candidate != current && candidate != next &&
                           pointInTriangle(vertices[candidate], a, b, c, orientation);
                });
                if (containsVertex) continue;

                triangles.push_back({a, b, c});
                indices.erase(indices.begin() + static_cast<std::ptrdiff_t>(i));
                clippedEar = true;
                break;
            }
            if (!clippedEar) return {};
        }
        triangles.push_back({vertices[indices[0]], vertices[indices[1]], vertices[indices[2]]});
        return triangles;
    }

    // SAT between two convex polygons. The normal points from `first` towards
    // `second`; penetration is the smallest overlap. nullopt when they don't touch.
    inline std::optional<Contact> intersectConvex(const std::span<const sf::Vector2f> first,
                                                  const std::span<const sf::Vector2f> second) {
        float minimumOverlap = std::numeric_limits<float>::max();
        sf::Vector2f minimumAxis{};

        const auto project = [](const std::span<const sf::Vector2f> points, const sf::Vector2f axis) {
            float low = points.front().dot(axis);
            float high = low;
            for (const auto point : points) {
                const float projection = point.dot(axis);
                low = std::min(low, projection);
                high = std::max(high, projection);
            }
            return std::pair{low, high};
        };

        // false as soon as one edge normal of source separates the shapes
        const auto testAxes = [&](const std::span<const sf::Vector2f> source) {
            for (std::size_t i = 0; i < source.size(); ++i) {
                const auto edge = source[(i + 1) % source.size()] - source[i];
                const float length = edge.length();
                if (length <= Epsilon) continue;
                const sf::Vector2f axis(edge.y / length, -edge.x / length);
                const auto [firstMin, firstMax] = project(first, axis);
                const auto [secondMin, secondMax] = project(second, axis);
                const float positiveOverlap = firstMax - secondMin;
                const float negativeOverlap = secondMax - firstMin;
                if (positiveOverlap <= Epsilon || negativeOverlap <= Epsilon) return false;
                const float overlap = std::min(positiveOverlap, negativeOverlap);
                if (overlap < minimumOverlap) {
                    minimumOverlap = overlap;
                    minimumAxis = positiveOverlap < negativeOverlap ? axis : -axis;
                }
            }
            return true;
        };

        if (!testAxes(first) || !testAxes(second) || minimumOverlap == std::numeric_limits<float>::max()) {
            return std::nullopt;
        }
        return Contact{minimumAxis, minimumOverlap};
    }

    // the box in world space: centre and axes through the transform, extents scaled
    inline components::OBB2D transformOBB(const components::OBB2D& box, const components::Transform& transform) {
        const auto& matrix = transform.getTransform();
        auto result = box;
        result.center = matrix.transformPoint(box.center);
        const sf::Vector2f origin = matrix.transformPoint({0.f, 0.f});
        for (std::size_t i = 0; i < 2; ++i) {
            const sf::Vector2f axis = matrix.transformPoint(box.axes[i]) - origin;
            const float length = axis.length();
            (i == 0 ? result.extents.x : result.extents.y) *= length;
            result.axes[i] = axis / length;
        }
        return result;
    }

    // SAT between two oriented boxes
    inline bool checkOBBIntersection2D(const components::OBB2D& a, const components::OBB2D& b) {
        const sf::Vector2f offset = b.center - a.center;
        const auto radius = [](const components::OBB2D& box, const sf::Vector2f axis) {
            return box.extents.x * std::abs(box.axes[0].dot(axis)) + box.extents.y * std::abs(box.axes[1].dot(axis));
        };
        return std::ranges::none_of(std::array{a.axes[0], a.axes[1], b.axes[0], b.axes[1]}, [&](const sf::Vector2f axis) {
            return std::abs(offset.dot(axis)) > radius(a, axis) + radius(b, axis);
        });
    }
}

#endif //METEORSHIP_COLLISIONGEOMETRY_H
