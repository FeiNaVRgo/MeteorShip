#ifndef METEORSHIP_SPATIALINDEX_H
#define METEORSHIP_SPATIALINDEX_H

#include <algorithm>
#include <cstddef>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Spatial/ChunkGrid.h"
#include "engine/Spatial/Quadtree.h"

namespace ms::engine::spatial {
    // Where entities are, for physics, hits, blasts, targeting and scripts. The world is
    // split into fixed square chunks (ChunkGrid). A rectangle of them around the camera
    // is active, and each active chunk has its own quadtree whose root is the chunk. The
    // chunks outside that rectangle index nothing, so whatever is there is invisible to
    // queries. SpatialIndexSystem picks the active chunks and rebuilds their trees every
    // step with activate() + insertNew().
    //
    // An entity whose bounds cross a chunk border is put in the tree of every active
    // chunk it reaches; queries that look at several chunks return it once.
    class SpatialIndex {
    public:
        static constexpr float DefaultChunkSize = 1024.f;

    private:
        ChunkGrid chunkGrid;
        QuadtreeLimits treeLimits;
        ChunkRange active;
        // The trees of the active chunks, in active.indexOf() order. The trees past
        // active.count() are spares: activate() hands them to whichever chunks are active
        // next, so their node pools are reused and a warm rebuild allocates nothing.
        std::vector<Quadtree> trees;

        // calls f(tree) for each active chunk in the range (a const tree when called on a
        // const index)
        template<typename Self, typename F>
        void forEachTreeIn(this Self& self, const ChunkRange& range, F&& f) {
            const auto inside = range.overlap(self.active);
            if (inside.empty()) return;
            inside.forEach([&](const ChunkCoord chunk) { f(self.trees[self.active.indexOf(chunk)]); });
        }

        // sorts the part of the result added by one query and drops repeats
        static void dedupe(std::vector<ecs::Entity>& result, const std::size_t start) {
            const auto first = result.begin() + static_cast<std::ptrdiff_t>(start);
            std::sort(first, result.end());
            result.erase(std::unique(first, result.end()), result.end());
        }

    public:
        explicit SpatialIndex(const float chunkSize = DefaultChunkSize, const QuadtreeLimits limits = {})
            : chunkGrid(chunkSize), treeLimits(limits) {}

        [[nodiscard]] const ChunkGrid& grid() const { return chunkGrid; }
        [[nodiscard]] const ChunkRange& activeRange() const { return active; }
        [[nodiscard]] std::size_t activeCount() const { return active.count(); }
        [[nodiscard]] bool isActive(const ChunkCoord chunk) const { return active.contains(chunk); }

        // the rectangle the active chunks cover; nothing outside it is indexed
        [[nodiscard]] sf::FloatRect activeBounds() const { return chunkGrid.boundsOf(active); }

        // Makes these chunks the active ones, each with an empty tree.
        void activate(const ChunkRange& chunks) {
            active = chunks;
            const auto count = active.count();
            while (trees.size() < count) trees.emplace_back(sf::FloatRect{}, treeLimits);
            active.forEach([this](const ChunkCoord chunk) {
                trees[active.indexOf(chunk)].reset(chunkGrid.boundsOf(chunk));
            });
        }

        // Makes the chunks the area reaches into the active ones, each with an empty tree.
        void activate(const sf::FloatRect& area) { activate(chunkGrid.rangeOf(area)); }

        // Empties every tree; the same chunks stay active.
        void clear() {
            for (std::size_t i = 0; i < active.count(); ++i) trees[i].clear();
        }

        // Indexes the entity in every active chunk its bounds reach. Only valid when it
        // isn't indexed yet, e.g. right after activate() or for a new entity; it is
        // dropped when its bounds are outside the active chunks.
        void insertNew(const ecs::Entity entity, const sf::FloatRect& bounds) {
            forEachTreeIn(chunkGrid.rangeOf(bounds), [&](Quadtree& tree) { tree.insertNew(entity, bounds); });
        }

        // The slow path for scripts and one-off moves: forgets the entity everywhere
        // first. The index is rebuilt every step, so this only lasts until the next one.
        void insert(const ecs::Entity entity, const sf::FloatRect& bounds) {
            remove(entity);
            insertNew(entity, bounds);
        }

        void update(const ecs::Entity entity, const sf::FloatRect& bounds) { insert(entity, bounds); }

        // walks every active chunk's whole tree
        void remove(const ecs::Entity entity) {
            for (std::size_t i = 0; i < active.count(); ++i) trees[i].remove(entity);
        }

        // Appends every entity whose bounds overlap `bounds` to `result` (which is not
        // cleared first), each once. Pass the same vector every step to avoid allocating.
        void queryInto(const sf::FloatRect& bounds, std::vector<ecs::Entity>& result) const {
            const auto start = result.size();
            int chunks = 0;
            forEachTreeIn(chunkGrid.rangeOf(bounds), [&](const Quadtree& tree) {
                tree.queryInto(bounds, result);
                ++chunks;
            });
            // each tree's answer has no repeats already; only an entity in two chunks can repeat
            if (chunks > 1) dedupe(result, start);
        }

        [[nodiscard]] std::vector<ecs::Entity> query(const sf::FloatRect& bounds) const {
            std::vector<ecs::Entity> result;
            queryInto(bounds, result);
            return result;
        }

        // entities whose bounds overlap the circle
        void queryInto(const float radius, const sf::Vector2f point, std::vector<ecs::Entity>& result) const {
            const sf::Vector2f half{radius, radius};
            const auto start = result.size();
            int chunks = 0;
            forEachTreeIn(chunkGrid.rangeOf({point - half, half * 2.f}), [&](const Quadtree& tree) {
                tree.queryInto(radius, point, result);
                ++chunks;
            });
            if (chunks > 1) dedupe(result, start);
        }

        [[nodiscard]] std::vector<ecs::Entity> query(const float radius, const sf::Vector2f point) const {
            std::vector<ecs::Entity> result;
            queryInto(radius, point, result);
            return result;
        }

        // everything indexed, each once (allocates; for scripts and debugging)
        [[nodiscard]] std::vector<ecs::Entity> queryAll() const {
            std::vector<ecs::Entity> result;
            for (std::size_t i = 0; i < active.count(); ++i) {
                const auto entities = trees[i].queryAll();
                result.insert(result.end(), entities.begin(), entities.end());
            }
            dedupe(result, 0);
            return result;
        }

        // calls f(ChunkCoord, const Quadtree&) for every active chunk, row by row
        template<typename F>
        void forEachChunk(F&& f) const {
            active.forEach([&](const ChunkCoord chunk) { f(chunk, trees[active.indexOf(chunk)]); });
        }

        // calls f(bounds, depth) for every node of every active chunk's tree (debug drawing)
        template<typename F>
        void forEachNode(F&& f) const {
            for (std::size_t i = 0; i < active.count(); ++i) trees[i].forEachNode(f);
        }

        // quadtree nodes in all active chunks, roots included (for the debug overlay)
        [[nodiscard]] std::size_t nodeCount() const {
            std::size_t count = 0;
            for (std::size_t i = 0; i < active.count(); ++i) count += trees[i].nodeCount();
            return count;
        }
    };
}

#endif //METEORSHIP_SPATIALINDEX_H
