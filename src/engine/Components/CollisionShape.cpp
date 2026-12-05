#include "engine/Components/CollisionShape.h"

#include <utility>

#include "engine/Systems/Physics/CollisionGeometry.h"

namespace ms::engine::components {
    CollisionShape::CollisionShape(std::vector<sf::Vector2f> vertices)
        : vertices(std::move(vertices)), triangles(systems::collision_geometry::triangulate(this->vertices)) {}
}
