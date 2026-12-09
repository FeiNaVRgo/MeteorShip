#include "engine/Systems/Physics/CollisionSystem.h"

#include <algorithm>
#include <format>
#include <ranges>
#include <span>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "engine/Components/BoundingBox.h"
#include "engine/Components/CollisionShape.h"
#include "engine/Components/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Systems/Physics/CollisionGeometry.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"
#include "engine/Systems/Spatial/BroadPhase.h"
#include "engine/Utility/Math.h"

namespace ms::engine::systems {
    void CollisionSystem::transformShape(const std::size_t shapeIndex) {
        const auto& shape = shapes[shapeIndex];
        const auto& transform =
            getWorld().getECS().getComponent<components::Transform>(shape.entity).getTransform();
        auto& transformed = transformedTriangles[shapeIndex];
        transformed.clear();
        for (const auto& triangle : shape.shape->getTriangles()) {
            components::CollisionShape::Triangle worldTriangle;
            for (std::size_t vertex = 0; vertex < 3; ++vertex) {
                worldTriangle[vertex] = transform.transformPoint(triangle[vertex]);
            }
            transformed.push_back({worldTriangle, utility::boundsOf(worldTriangle)});
        }
    }

    bool CollisionSystem::detectTriangles(OpenCLCollisionDetector& detector) {
        if (detector.isActive() && trianglePairs.size() >= detector.getMinimumPairs() &&
            detector.detect(trianglePairs, triangleContacts)) {
            return true;
        }
        triangleContacts.resize(trianglePairs.size());
        for (std::size_t index = 0; index < trianglePairs.size(); ++index) {
            const auto& pair = trianglePairs[index];
            const auto contact = collision_geometry::intersectConvex(
                std::span<const sf::Vector2f>(pair.first), std::span<const sf::Vector2f>(pair.second));
            triangleContacts[index] = contact
                ? SatContact{.intersects = true, .normal = contact->normal, .penetration = contact->penetration}
                : SatContact{};
        }
        return false;
    }

    void CollisionSystem::update(float) {
        stepUsedGpu = false;
        stepTrianglePairs = 0;
        detectAndResolve();
        getWorld().getDebugStats().set("Tri pairs", std::format("{} ({})", stepTrianglePairs, stepUsedGpu ? "GPU" : "CPU"));
    }

    void CollisionSystem::detectAndResolve() {
        auto& world = getWorld();
        auto& detector = world.getCollisionDetector();
        auto& entityManager = world.getECS();
        const auto& index = world.getSpatialIndex();

        shapes.clear();
        shapeIndices.clear();
        entityManager.view<
            components::CollisionShape, components::BoundingBox, components::Transform>()
            .each([this](
                const ecs::Entity entity,
                const components::CollisionShape& shape,
                const components::BoundingBox& boundingBox,
                const components::Transform&) {
                shapeIndices.emplace(entity, shapes.size());
                shapes.push_back({entity, boundingBox.bounds, &shape});
            });

        // only shapes with triangles can touch anything
        const auto collides = [this](const ecs::Entity entity) {
            const auto found = shapeIndices.find(entity);
            return found != shapeIndices.end() && !shapes[found->second].shape->getTriangles().empty();
        };
        overlappingPairs(index, shapes | std::views::filter([](const ShapeData& shape) {
                             return !shape.shape->getTriangles().empty();
                         }),
                         collides, candidates, entityPairs);

        // look the shapes up once per pair, not once per pair per solver pass
        pairs.clear();
        transformedTriangles.resize(shapes.size());
        needsTransform.assign(shapes.size(), 0);
        for (const auto& [first, second] : entityPairs) {
            const auto firstShape = shapeIndices.at(first);
            const auto secondShape = shapeIndices.at(second);
            pairs.push_back({first, second, firstShape, secondShape});
            // only shapes that can touch something are transformed at all
            needsTransform[firstShape] = 1;
            needsTransform[secondShape] = 1;
        }

        constexpr std::size_t solverIterations = 8;
        for (std::size_t iteration = 0; iteration < solverIterations; ++iteration) {
            for (std::size_t shapeIndex = 0; shapeIndex < shapes.size(); ++shapeIndex) {
                if (!needsTransform[shapeIndex]) continue;
                transformShape(shapeIndex);
                needsTransform[shapeIndex] = 0;
            }

            // every pair of triangles whose bounds touch, from every shape pair
            trianglePairs.clear();
            trianglePairOwner.clear();
            for (std::size_t pairIndex = 0; pairIndex < pairs.size(); ++pairIndex) {
                const auto& pair = pairs[pairIndex];
                const auto& firstTriangles = transformedTriangles[pair.firstShape];
                const auto& secondTriangles = transformedTriangles[pair.secondShape];
                for (const auto& firstTriangle : firstTriangles) {
                    for (const auto& secondTriangle : secondTriangles) {
                        if (!utility::overlaps(firstTriangle.bounds, secondTriangle.bounds)) {
                            continue;
                        }
                        trianglePairs.push_back({firstTriangle.vertices, secondTriangle.vertices});
                        trianglePairOwner.push_back(pairIndex);
                    }
                }
            }
            if (iteration == 0) stepTrianglePairs = trianglePairs.size();
            if (trianglePairs.empty()) {
                break;
            }
            if (detectTriangles(detector)) stepUsedGpu = true;

            // the deepest triangle contact stands for the whole shape pair
            contacts.assign(pairs.size(), std::nullopt);
            bool foundContact = false;
            for (std::size_t index = 0; index < triangleContacts.size(); ++index) {
                const auto& contact = triangleContacts[index];
                if (!contact.intersects) continue;
                auto& bestContact = contacts[trianglePairOwner[index]];
                if (!bestContact || contact.penetration > bestContact->penetration) {
                    bestContact = collision_geometry::Contact{contact.normal, contact.penetration};
                    foundContact = true;
                }
            }

            if (!foundContact) {
                break;
            }

            bool correctedPosition = false;
            for (std::size_t index = 0; index < pairs.size(); ++index) {
                if (!contacts[index]) {
                    continue;
                }
                const auto& pair = pairs[index];
                if (resolve(
                        Event::CollisionDetected{
                            .first = pair.first,
                            .second = pair.second,
                            .normal = contacts[index]->normal,
                            .penetration = contacts[index]->penetration
                        })) {
                    correctedPosition = true;
                    // these two moved, so the next pass needs their new triangles
                    needsTransform[pair.firstShape] = 1;
                    needsTransform[pair.secondShape] = 1;
                }
            }
            if (!correctedPosition) {
                break;
            }
        }
    }
}
