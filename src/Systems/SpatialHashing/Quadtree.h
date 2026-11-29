#ifndef METEORSHIP_QUADTREE_H
#define METEORSHIP_QUADTREE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics.hpp>

#include "ECS/ECS.h"

namespace ms::systems {
    static inline constexpr uint8_t MAX_ENTITIES_IN_NODE = 8;
    static inline constexpr uint8_t MAX_QUADTREE_DEPTH = 4;

    enum class ENodesChildren : uint8_t {
        TopLeft = 0,
        TopRight = 1,
        BottomLeft = 2,
        BottomRight = 3,
    };

    struct EntityBounds {
        ecs::Entity entity;
        sf::FloatRect bounds;
    };

    // The tree is rebuilt every step, so its nodes live in one pool that is reused:
    // reset() only rewinds the pool, and each node keeps the capacity of its entity
    // list, so after the first few steps a rebuild allocates nothing (M8).
    // Nodes refer to each other by index, because the pool can grow while splitting.
    class Quadtree {
        struct Node {
            sf::FloatRect bounds;
            std::vector<EntityBounds> entities;
            // index of the first of four children in the pool, or -1 for a leaf
            int firstChild = -1;
            uint8_t depth = 0;

            [[nodiscard]] bool isLeaf() const { return firstChild < 0; }
        };

        std::vector<Node> nodes;
        std::size_t usedNodes = 0;

    public:
        sf::FloatRect worldBounds;

        explicit Quadtree(const sf::FloatRect& bounds) : worldBounds(bounds) {
            resetRoot();
        }

        Quadtree(
            const float x,
            const float y,
            const float width,
            const float height)
            : worldBounds({{x, y}, {width, height}}) {
            resetRoot();
        }

        Quadtree(const Quadtree&) = delete;
        Quadtree& operator=(const Quadtree&) = delete;
        Quadtree(Quadtree&&) = default;
        Quadtree& operator=(Quadtree&&) = default;

        void insert(const ecs::Entity entity, const sf::FloatRect& bounds) {
            remove(entity);
            insertNew(entity, bounds);
        }

        void remove(const ecs::Entity entity) {
            remove(entity, 0);
        }

        void update(const ecs::Entity entity, const sf::FloatRect& newBounds) {
            insert(entity, newBounds);
        }

        // Appends every entity whose bounds overlap `bounds` to `result` (which is
        // not cleared first), each once. Pass the same vector every step to avoid
        // allocating.
        void queryInto(const sf::FloatRect& bounds, std::vector<ecs::Entity>& result) const {
            const auto start = static_cast<std::ptrdiff_t>(result.size());
            query(bounds, 0, result);
            dedupe(result, start);
        }

        [[nodiscard]] std::vector<ecs::Entity> query(const sf::FloatRect& bounds) const {
            std::vector<ecs::Entity> result;
            queryInto(bounds, result);
            return result;
        }

        // Entities whose bounds overlap the circle (a box query, then filtered by the
        // distance from the circle centre to the closest point of each bounds).
        void queryInto(const float radius, const sf::Vector2f point, std::vector<ecs::Entity>& result) const {
            const sf::Vector2f half = {radius, radius};
            const sf::FloatRect box(point - half, {2.f * radius, 2.f * radius});
            const auto start = static_cast<std::ptrdiff_t>(result.size());
            queryCircle(box, point, radius, 0, result);
            dedupe(result, start);
        }

        [[nodiscard]] std::vector<ecs::Entity> query(const float radius, const sf::Vector2f point) const {
            std::vector<ecs::Entity> result;
            queryInto(radius, point, result);
            return result;
        }

        [[nodiscard]] std::vector<ecs::Entity> queryPotential(const sf::FloatRect& bounds) const {
            return query(bounds);
        }

        [[nodiscard]] std::vector<ecs::Entity> queryAll() const {
            std::vector<ecs::Entity> result;
            collectAll(0, result);
            dedupe(result, 0);
            return result;
        }

        void clear() {
            resetRoot();
        }

        // Empties the tree and moves it to new bounds. Pair with insertNew() to rebuild it.
        void reset(const sf::FloatRect& bounds) {
            worldBounds = bounds;
            resetRoot();
        }

        // Like insert(), but skips the whole-tree remove() walk. Only valid when the
        // entity is not in the tree yet, e.g. right after reset().
        void insertNew(const ecs::Entity entity, const sf::FloatRect& bounds) {
            if (nodes[0].bounds.findIntersection(bounds)) {
                insert({entity, bounds}, 0);
            }
        }

        void draw(sf::RenderTarget& renderTarget) const {
            draw(0, renderTarget);
        }

        // number of nodes in the tree, root included (for the debug overlay)
        [[nodiscard]] std::size_t nodeCount() const { return nodeCount(0); }

    private:
        // sorts the part of the result added by this query and drops repeats (an
        // entity that straddles a node edge is stored in several leaves)
        static void dedupe(std::vector<ecs::Entity>& result, const std::ptrdiff_t start) {
            const auto first = result.begin() + start;
            std::sort(first, result.end());
            result.erase(std::unique(first, result.end()), result.end());
        }

        [[nodiscard]] std::size_t nodeCount(const std::size_t index) const {
            std::size_t count = 1;
            const auto& node = nodes[index];
            if (!node.isLeaf()) {
                for (int child = 0; child < 4; ++child) count += nodeCount(node.firstChild + child);
            }
            return count;
        }

        // a node from the pool, emptied; may grow the pool, so don't hold Node& across it
        std::size_t allocateNode(const sf::FloatRect& bounds, const uint8_t depth) {
            if (usedNodes == nodes.size()) nodes.emplace_back();
            auto& node = nodes[usedNodes];
            node.bounds = bounds;
            node.entities.clear();
            node.firstChild = -1;
            node.depth = depth;
            return usedNodes++;
        }

        void resetRoot() {
            usedNodes = 0;
            allocateNode(worldBounds, 0);
        }

        static void drawRect(
            const sf::FloatRect& rect,
            sf::RenderTarget& renderTarget) {
            constexpr float thickness = 2.f;
            sf::RectangleShape rectangle;
            rectangle.setSize(rect.size - sf::Vector2{thickness * 2.f, thickness * 2.f});
            rectangle.setFillColor(sf::Color::Transparent);
            rectangle.setOutlineColor(sf::Color::Red);
            rectangle.setOutlineThickness(thickness);
            rectangle.setPosition(rect.position + sf::Vector2(thickness, thickness));
            renderTarget.draw(rectangle);
        }

        void draw(const std::size_t index, sf::RenderTarget& renderTarget) const {
            const auto& node = nodes[index];
            drawRect(node.bounds, renderTarget);
            if (node.isLeaf()) return;
            for (int child = 0; child < 4; ++child) draw(node.firstChild + child, renderTarget);
        }

        static sf::FloatRect childBounds(const sf::FloatRect& parent, const ENodesChildren childType) {
            const sf::Vector2f half = parent.size / 2.f;
            sf::Vector2f position = parent.position;
            switch (childType) {
                case ENodesChildren::TopLeft:
                    break;
                case ENodesChildren::TopRight:
                    position.x += half.x;
                    break;
                case ENodesChildren::BottomLeft:
                    position.y += half.y;
                    break;
                case ENodesChildren::BottomRight:
                    position += half;
                    break;
            }
            return {position, half};
        }

        void insert(const EntityBounds& entity, const std::size_t index) {
            if (nodes[index].isLeaf()) {
                nodes[index].entities.push_back(entity);
                if (nodes[index].entities.size() > MAX_ENTITIES_IN_NODE &&
                    nodes[index].depth < MAX_QUADTREE_DEPTH) {
                    split(index);
                }
                return;
            }
            const int firstChild = nodes[index].firstChild;
            for (int child = 0; child < 4; ++child) {
                if (nodes[firstChild + child].bounds.findIntersection(entity.bounds)) {
                    insert(entity, firstChild + child);
                }
            }
        }

        void split(const std::size_t index) {
            const sf::FloatRect bounds = nodes[index].bounds;
            const auto depth = static_cast<uint8_t>(nodes[index].depth + 1);
            // the four children sit next to each other in the pool
            const auto firstChild = allocateNode(childBounds(bounds, ENodesChildren::TopLeft), depth);
            for (uint8_t child = 1; child < 4; ++child) {
                allocateNode(childBounds(bounds, static_cast<ENodesChildren>(child)), depth);
            }
            auto& node = nodes[index]; // the pool may have moved
            node.firstChild = static_cast<int>(firstChild);
            std::vector<EntityBounds> toDistribute;
            toDistribute.swap(node.entities);
            for (const auto& entity : toDistribute) {
                for (int child = 0; child < 4; ++child) {
                    if (nodes[firstChild + child].bounds.findIntersection(entity.bounds)) {
                        insert(entity, firstChild + child);
                    }
                }
            }
            // hand the emptied list back so its capacity is reused
            toDistribute.clear();
            nodes[index].entities.swap(toDistribute);
        }

        // Removing walks the whole tree. The game rebuilds the tree each step with
        // reset() + insertNew() instead; this is for scripts and one-off inserts.
        void remove(const ecs::Entity entity, const std::size_t index) {
            std::erase_if(nodes[index].entities, [entity](const EntityBounds& entry) {
                return entry.entity == entity;
            });
            if (nodes[index].isLeaf()) return;
            const int firstChild = nodes[index].firstChild;
            for (int child = 0; child < 4; ++child) remove(entity, firstChild + child);
            if (canJoin(index)) join(index);
        }

        [[nodiscard]] bool canJoin(const std::size_t index) const {
            const int firstChild = nodes[index].firstChild;
            std::size_t total = 0;
            for (int child = 0; child < 4; ++child) {
                const auto& node = nodes[firstChild + child];
                if (!node.isLeaf()) return false;
                total += node.entities.size();
            }
            // counting duplicates too only makes joining a little more cautious
            return total <= MAX_ENTITIES_IN_NODE;
        }

        // Pulls the children's entities up. The children stay in the pool unused
        // until the next reset().
        void join(const std::size_t index) {
            const int firstChild = nodes[index].firstChild;
            for (int child = 0; child < 4; ++child) {
                for (const auto& entry : nodes[firstChild + child].entities) {
                    auto& entities = nodes[index].entities;
                    if (std::ranges::none_of(entities, [&entry](const EntityBounds& e) {
                            return e.entity == entry.entity;
                        })) {
                        entities.push_back(entry);
                    }
                }
                nodes[firstChild + child].entities.clear();
            }
            nodes[index].firstChild = -1;
        }

        void query(const sf::FloatRect& bounds, const std::size_t index, std::vector<ecs::Entity>& result) const {
            const auto& node = nodes[index];
            if (!node.bounds.findIntersection(bounds)) return;
            for (const auto& entry : node.entities) {
                if (entry.bounds.findIntersection(bounds)) result.push_back(entry.entity);
            }
            if (node.isLeaf()) return;
            for (int child = 0; child < 4; ++child) query(bounds, node.firstChild + child, result);
        }

        // walks the tree, not the pool: children dropped by join() are still in the pool
        void collectAll(const std::size_t index, std::vector<ecs::Entity>& result) const {
            const auto& node = nodes[index];
            for (const auto& entry : node.entities) result.push_back(entry.entity);
            if (node.isLeaf()) return;
            for (int child = 0; child < 4; ++child) collectAll(node.firstChild + child, result);
        }

        void queryCircle(const sf::FloatRect& box, const sf::Vector2f point, const float radius,
                         const std::size_t index, std::vector<ecs::Entity>& result) const {
            const auto& node = nodes[index];
            if (!node.bounds.findIntersection(box)) return;
            for (const auto& [entity, bounds] : node.entities) {
                const sf::Vector2f closest{
                    std::clamp(point.x, bounds.position.x, bounds.position.x + bounds.size.x),
                    std::clamp(point.y, bounds.position.y, bounds.position.y + bounds.size.y)};
                const auto offset = closest - point;
                if (offset.x * offset.x + offset.y * offset.y <= radius * radius) {
                    result.push_back(entity);
                }
            }
            if (node.isLeaf()) return;
            for (int child = 0; child < 4; ++child) {
                queryCircle(box, point, radius, node.firstChild + child, result);
            }
        }
    };
}

#endif //METEORSHIP_QUADTREE_H
