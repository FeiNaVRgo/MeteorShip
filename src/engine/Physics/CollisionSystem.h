#ifndef METEORSHIP_COLLISIONSYSTEM_H
#define METEORSHIP_COLLISIONSYSTEM_H

#include <cstddef>
#include <functional>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "engine/Physics/CollisionShape.h"
#include "engine/ECS/Entity.h"
#include "engine/ECS/System.h"
#include "engine/Events/Event.h"
#include "engine/Physics/CollisionGeometry.h"
#include "engine/Physics/OpenCLCollisionDetector.h"

namespace ms::engine::physics {
    // Pushes overlapping collision shapes apart: broad phase through the chunks' quadtrees,
    // then SAT on triangle pairs (on the GPU for big batches), resolved by the game's
    // resolver (MeteorShip: world::resolveCollision) over a few solver passes.
    class CollisionSystem : public ecs::System {
    public:
        // moves the pair apart (or leaves it, for pairs that pass through each other);
        // returns whether a position changed, so the solver knows to run another pass
        using Resolver = std::function<bool(const Event::CollisionDetected&)>;

    private:
        Resolver resolve;
        // runs the triangle tests of big batches on the GPU (it falls back to the CPU itself)
        OpenCLCollisionDetector& detector;

        struct ShapeData {
            ecs::Entity entity;
            sf::FloatRect bounds;
            const CollisionShape* shape;
        };
        struct TransformedTriangle {
            CollisionShape::Triangle vertices;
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
        // the triangle pairs of one solver pass in one flat list, so the GPU can take
        // them in a single call (M5); trianglePairOwner[i] is the index into pairs
        std::vector<SatTrianglePair> trianglePairs;
        std::vector<std::size_t> trianglePairOwner;
        std::vector<SatContact> triangleContacts;

        // this step's, put up on the world's debug stats ("Tri pairs")
        std::size_t stepTrianglePairs = 0; // in the first solver pass
        bool stepUsedGpu = false;          // any pass ran on the GPU

        void transformShape(std::size_t shapeIndex);
        // fills triangleContacts for trianglePairs; returns true if the GPU did it
        bool detectTriangles(OpenCLCollisionDetector& detector);
        void detectAndResolve();

    public:
        CollisionSystem(Resolver resolve, OpenCLCollisionDetector& detector)
            : resolve(std::move(resolve)), detector(detector) {}

        void update(float deltaTime) override;
    };
}

#endif //METEORSHIP_COLLISIONSYSTEM_H
