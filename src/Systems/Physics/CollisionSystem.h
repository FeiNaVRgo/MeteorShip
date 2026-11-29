#ifndef METEORSHIP_COLLISIONSYSTEM_H
#define METEORSHIP_COLLISIONSYSTEM_H

#include <cstddef>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "Components/CollisionShape.h"
#include "ECS/ECS.h"
#include "Systems/Physics/CollisionGeometry.h"

namespace ms::systems {
    class CollisionResponseSystem;

    class CollisionSystem : public ecs::System {
        CollisionResponseSystem* collisionResponseSystem = nullptr;

        struct ShapeData {
            ecs::Entity entity;
            sf::FloatRect bounds;
            const components::CollisionShape* shape;
        };
        struct TransformedTriangle {
            components::CollisionShape::Triangle vertices;
            sf::FloatRect bounds;
        };
        struct CandidatePair {
            ecs::Entity first;
            ecs::Entity second;
            std::size_t firstShape;
            std::size_t secondShape;
        };

        // scratch buffers kept between steps, so a step allocates nothing once warm (M8)
        std::vector<ShapeData> shapes;
        std::unordered_map<ecs::Entity, std::size_t> shapeIndices;
        std::vector<ecs::Entity> candidates;
        std::vector<std::pair<ecs::Entity, ecs::Entity>> entityPairs;
        std::vector<CandidatePair> pairs;
        // each shape's triangles in world space; only redone for shapes that moved
        std::vector<std::vector<TransformedTriangle>> transformedTriangles;
        std::vector<char> needsTransform;
        std::vector<std::optional<collision_geometry::Contact>> contacts;

        void transformShape(std::size_t shapeIndex);

    public:
        explicit CollisionSystem(CollisionResponseSystem& responseSystem)
            : collisionResponseSystem(&responseSystem) {}
        explicit CollisionSystem()
            : collisionResponseSystem(nullptr) {}

        void update(float deltaTime) override;

        void setCollisionResponseSystem(CollisionResponseSystem* pcollisionResponseSystem);
    };
}

#endif //METEORSHIP_COLLISIONSYSTEM_H
