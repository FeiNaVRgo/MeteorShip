#include "engine/Physics/CollisionShape.h"

#include <utility>

#include "engine/Physics/CollisionGeometry.h"

namespace ms::engine::physics {
    CollisionShape::CollisionShape(std::vector<sf::Vector2f> vertices)
        : vertices(std::move(vertices)), triangles(collision_geometry::triangulate(this->vertices)) {}
}
