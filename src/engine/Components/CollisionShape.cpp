#include "CollisionShape.h"

#include <utility>

#include "Systems/Physics/CollisionGeometry.h"

namespace ms::components {
    CollisionShape::CollisionShape(std::vector<sf::Vector2f> vertices)
        : vertices(std::move(vertices)), triangles(systems::collision_geometry::triangulate(this->vertices)) {}
}
