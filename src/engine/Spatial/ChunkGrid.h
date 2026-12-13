#ifndef METEORSHIP_CHUNKGRID_H
#define METEORSHIP_CHUNKGRID_H

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::engine::systems {
    // A chunk's place in the grid. Chunk (0, 0) covers [0, size) on both axes, chunk
    // (-1, 0) the size pixels to its left, and y grows downwards like the screen's.
    struct ChunkCoord {
        int x = 0;
        int y = 0;

        auto operator<=>(const ChunkCoord&) const = default;
    };

    struct ChunkCoordHash {
        std::size_t operator()(const ChunkCoord chunk) const noexcept {
            const auto x = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.x));
            const auto y = static_cast<std::uint64_t>(static_cast<std::uint32_t>(chunk.y));
            return std::hash<std::uint64_t>{}(x << 32 | y);
        }
    };

    // The chunks from min to max, both included: a rectangle of chunks. Empty when max
    // is left of or above min (the default one is empty).
    struct ChunkRange {
        ChunkCoord min{0, 0};
        ChunkCoord max{-1, -1};

        bool operator==(const ChunkRange&) const = default;

        [[nodiscard]] bool empty() const { return max.x < min.x || max.y < min.y; }
        [[nodiscard]] int width() const { return empty() ? 0 : max.x - min.x + 1; }
        [[nodiscard]] int height() const { return empty() ? 0 : max.y - min.y + 1; }
        [[nodiscard]] std::size_t count() const {
            return static_cast<std::size_t>(width()) * static_cast<std::size_t>(height());
        }

        [[nodiscard]] bool contains(const ChunkCoord chunk) const {
            return chunk.x >= min.x && chunk.x <= max.x && chunk.y >= min.y && chunk.y <= max.y;
        }

        // n more chunks on every side (fewer when n is negative)
        [[nodiscard]] ChunkRange grown(const int n) const {
            if (empty()) return *this;
            return {{min.x - n, min.y - n}, {max.x + n, max.y + n}};
        }

        // the smallest range holding both (the other one when this is empty, and so on)
        [[nodiscard]] ChunkRange merged(const ChunkRange& other) const {
            if (empty()) return other;
            if (other.empty()) return *this;
            return {{std::min(min.x, other.min.x), std::min(min.y, other.min.y)},
                    {std::max(max.x, other.max.x), std::max(max.y, other.max.y)}};
        }

        [[nodiscard]] bool overlaps(const ChunkRange& other) const { return !overlap(other).empty(); }

        // the chunks that are in both ranges
        [[nodiscard]] ChunkRange overlap(const ChunkRange& other) const {
            return {{std::max(min.x, other.min.x), std::max(min.y, other.min.y)},
                    {std::min(max.x, other.max.x), std::min(max.y, other.max.y)}};
        }

        // where a chunk of this range is when its chunks are laid out row by row, top
        // row first: 0 to count() - 1. Only for chunks it contains.
        [[nodiscard]] std::size_t indexOf(const ChunkCoord chunk) const {
            return static_cast<std::size_t>(chunk.y - min.y) * static_cast<std::size_t>(width()) +
                   static_cast<std::size_t>(chunk.x - min.x);
        }

        // calls f(ChunkCoord) for every chunk, in indexOf() order
        template<typename F>
        void forEach(F&& f) const {
            for (int y = min.y; y <= max.y; ++y) {
                for (int x = min.x; x <= max.x; ++x) f(ChunkCoord{x, y});
            }
        }
    };

    // Splits the endless world into square chunks of a fixed size in world pixels
    // (one world pixel is one screen pixel), so the grid doesn't change with the window.
    class ChunkGrid {
        float chunkSize;

        // floor, not truncation, so -1 px is in chunk -1 and not in chunk 0. Clamped so
        // that a wild position (or NaN) still makes a valid coordinate and ranges built
        // from it can't overflow.
        [[nodiscard]] int chunkOf(const float position) const {
            constexpr float Limit = 1 << 28;
            const float chunk = std::floor(position / chunkSize);
            if (!(chunk > -Limit)) return -static_cast<int>(Limit);
            return static_cast<int>(std::min(chunk, Limit));
        }

    public:
        explicit ChunkGrid(const float size) : chunkSize(size) {}

        [[nodiscard]] float size() const { return chunkSize; }

        [[nodiscard]] ChunkCoord coordOf(const sf::Vector2f position) const {
            return {chunkOf(position.x), chunkOf(position.y)};
        }

        [[nodiscard]] sf::FloatRect boundsOf(const ChunkCoord chunk) const {
            return {{static_cast<float>(chunk.x) * chunkSize, static_cast<float>(chunk.y) * chunkSize},
                    {chunkSize, chunkSize}};
        }

        // the rectangle the chunks cover; empty for an empty range
        [[nodiscard]] sf::FloatRect boundsOf(const ChunkRange& range) const {
            if (range.empty()) return {};
            return {{static_cast<float>(range.min.x) * chunkSize, static_cast<float>(range.min.y) * chunkSize},
                    {static_cast<float>(range.width()) * chunkSize, static_cast<float>(range.height()) * chunkSize}};
        }

        // Every chunk the rectangle reaches into. A chunk it only touches with its right
        // or bottom edge is included too, which costs a look at one more chunk at most.
        [[nodiscard]] ChunkRange rangeOf(const sf::FloatRect& rect) const {
            return {coordOf(rect.position), coordOf(rect.position + rect.size)};
        }
    };
}

#endif //METEORSHIP_CHUNKGRID_H
