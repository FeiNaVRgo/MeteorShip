#include "CollisionSystem.h"

#include <algorithm>
#include <chrono>
#include <span>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Systems/Physics/CollisionGeometry.h"
#include "Systems/Physics/CollisionResponseSystem.h"
#include "Systems/Physics/OpenCLCollisionDetector.h"

namespace ms::systems {
    namespace {
        sf::FloatRect getBounds(
            const components::CollisionShape::Triangle& triangle) {
            float minX = triangle[0].x;
            float maxX = triangle[0].x;
            float minY = triangle[0].y;
            float maxY = triangle[0].y;
            for (std::size_t vertex = 1; vertex < triangle.size(); ++vertex) {
                minX = std::min(minX, triangle[vertex].x);
                maxX = std::max(maxX, triangle[vertex].x);
                minY = std::min(minY, triangle[vertex].y);
                maxY = std::max(maxY, triangle[vertex].y);
            }
            return {{minX, minY}, {maxX - minX, maxY - minY}};
        }
    }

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
            transformed.push_back({worldTriangle, getBounds(worldTriangle)});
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
        const auto start = std::chrono::steady_clock::now();
        lastUsedGpu = false;
        lastTrianglePairs = 0;
        detectAndResolve();
        lastUpdateSeconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    }

    void CollisionSystem::detectAndResolve() {
        auto& world = getWorld();
        auto& detector = world.getCollisionDetector();
        auto& entityManager = world.getECS();
        auto& quadtree = world.getQuadtree();
        if (!collisionResponseSystem) {
            throw std::logic_error("CollisionSystem requires a CollisionResponseSystem");
        }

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

        entityPairs.clear();
        for (const auto& shape : shapes) {
            if (shape.shape->getTriangles().empty()) {
                continue;
            }
            candidates.clear();
            quadtree.queryInto(shape.bounds, candidates);
            for (const auto candidate : candidates) {
                const auto candidateIndex = shapeIndices.find(candidate);
                if (candidate == shape.entity || candidateIndex == shapeIndices.end() ||
                    shapes[candidateIndex->second].shape->getTriangles().empty()) {
                    continue;
                }
                entityPairs.emplace_back(
                    std::min(shape.entity, candidate), std::max(shape.entity, candidate));
            }
        }
        std::ranges::sort(entityPairs);
        entityPairs.erase(std::ranges::unique(entityPairs).begin(), entityPairs.end());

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
                        if (!firstTriangle.bounds.findIntersection(secondTriangle.bounds)) {
                            continue;
                        }
                        trianglePairs.push_back({firstTriangle.vertices, secondTriangle.vertices});
                        trianglePairOwner.push_back(pairIndex);
                    }
                }
            }
            if (iteration == 0) lastTrianglePairs = trianglePairs.size();
            if (trianglePairs.empty()) {
                break;
            }
            if (detectTriangles(detector)) lastUsedGpu = true;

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
                if (collisionResponseSystem->resolveCollision(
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

    void CollisionSystem::setCollisionResponseSystem(CollisionResponseSystem *pcollisionResponseSystem) {
        this->collisionResponseSystem = pcollisionResponseSystem;
    }
}
