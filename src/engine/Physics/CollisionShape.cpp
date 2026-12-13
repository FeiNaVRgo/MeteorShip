#include "engine/Physics/CollisionShape.h"

#include <utility>

#include "engine/Physics/CollisionGeometry.h"

namespace ms::engine::components {
    CollisionShape::CollisionShape(std::vector<sf::Vector2f> vertices)
        : vertices(std::move(vertices)), triangles(systems::collision_geometry::triangulate(this->vertices)) {}
}
