#ifndef METEORSHIP_COLLISIONSYSTEM_H
#define METEORSHIP_COLLISIONSYSTEM_H

#include <cstddef>
#include <functional>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "engine/Components/CollisionShape.h"
#include "engine/ECS/Entity.h"
#include "engine/ECS/System.h"
#include "engine/Events/Event.h"
#include "engine/Systems/Physics/CollisionGeometry.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"

namespace ms::engine::systems {
    // Pushes overlapping collision shapes apart: broad phase through the chunks' quadtrees,
    // then SAT on triangle pairs (on the GPU for big batches), resolved by the game's
    // resolver (MeteorShip: CollisionResponseSystem) over a few solver passes.
    class CollisionSystem : public ecs::System {
    public:
        // moves the pair apart (or leaves it, for pairs that pass through each other);
        // returns whether a position changed, so the solver knows to run another pass
        using Resolver = std::function<bool(const Event::CollisionDetected&)>;

    private:
        Resolver resolve;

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
        // the triangle pairs of one solver pass in one flat list, so the GPU can take
        // them in a single call (M5); trianglePairOwner[i] is the index into pairs
        std::vector<SatTrianglePair> trianglePairs;
        std::vector<std::size_t> trianglePairOwner;
        std::vector<SatContact> triangleContacts;

        void transformShape(std::size_t shapeIndex);
        // fills triangleContacts for trianglePairs; returns true if the GPU did it
        bool detectTriangles(OpenCLCollisionDetector& detector);
        void detectAndResolve();

    public:
        // for the F1 overlay
        float lastUpdateSeconds = 0.f;
        std::size_t lastTrianglePairs = 0; // in the first solver pass of the last step
        bool lastUsedGpu = false;          // any pass of the last step ran on the GPU

        explicit CollisionSystem(Resolver resolve) : resolve(std::move(resolve)) {}

        void update(float deltaTime) override;
    };
}

#endif //METEORSHIP_COLLISIONSYSTEM_H
