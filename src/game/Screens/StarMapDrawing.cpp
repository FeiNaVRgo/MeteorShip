#include "game/Screens/StarMapDrawing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "game/Run/StarMap.h"
#include "ui/Graph/Graphics.h"

namespace ms::screens {
    using engine::spatial::ChunkCoord;
    using engine::spatial::ChunkGrid;
    using engine::spatial::ChunkRange;
    using run::StarMap;

    // ---- the view ----

    float MapView::radius() const { return std::min(area.size.x, area.size.y) / 2.f; }

    sf::Vector2f MapView::toMap(const sf::Vector2f world) const {
        return middle() + ((world - center) * scale).rotatedBy(-turn);
    }

    sf::Vector2f MapView::toWorld(const sf::Vector2f map) const {
        return center + (map - middle()).rotatedBy(turn) / scale;
    }

    sf::FloatRect MapView::worldBounds() const {
        sf::Vector2f half = round ? sf::Vector2f{radius(), radius()} : area.size / 2.f;
        if (!round && turn != sf::Angle::Zero) {
            const float corner = half.length();
            half = {corner, corner};
        }
        half /= scale;
        return {center - half, half * 2.f};
    }

    std::optional<std::pair<float, float>> MapView::rowAt(const float y) const {
        if (y < area.position.y || y > area.position.y + area.size.y) return std::nullopt;
        if (!round) return std::pair{area.position.x, area.position.x + area.size.x};
        const float r = radius(), up = y - middle().y;
        const float square = r * r - up * up;
        if (square <= 0.f) return std::nullopt;
        const float half = std::round(std::sqrt(square) / pixel) * pixel;
        return std::pair{middle().x - half, middle().x + half};
    }

    namespace {
        // ---- the ground ----

        // which colour the ground has in each cell; the chunk asked for last is kept, since
        // the next cell is mostly in it too
        class Ground {
            const StarMap& map;
            float cell;
            nk_color seen;
            std::vector<nk_color> covered; // by landmark
            ChunkCoord at{};
            const StarMap::Chunk* chunk = nullptr;

        public:
            Ground(const StarMap& map, const ChunkGrid& grid, const MapStyle& style)
                : map(map), cell(grid.size() / static_cast<float>(StarMap::CellSide)), seen(style.seen), chunk(map.find({})) {
                for (const auto& landmark : map.getLandmarks()) {
                    const auto found = std::ranges::find(style.regions, landmark.id, &std::pair<std::string, nk_color>::first);
                    covered.push_back(found == style.regions.end() ? seen : found->second);
                }
            }

            [[nodiscard]] float cellSize() const { return cell; }
            [[nodiscard]] int cellOf(const float position) const { return static_cast<int>(std::floor(position / cell)); }

            // nullptr where nothing was seen yet
            const nk_color* colorOf(const int column, const int row) {
                // (shifts round towards minus infinity, so cell -1 is in chunk -1)
                static_assert(StarMap::CellSide == 4);
                const ChunkCoord coord{column >> 2, row >> 2};
                if (coord != at) {
                    at = coord;
                    chunk = map.find(coord);
                }
                if (!chunk || !chunk->sees(column & 3, row & 3)) return nullptr;
                return chunk->landmark >= 0 ? &covered[static_cast<std::size_t>(chunk->landmark)] : &seen;
            }
        };

        // boxes made row by row: one that goes on as it was in the row above gets taller
        class Boxes {
            std::vector<MapBox> done;
            std::vector<MapBox> above, row;

        public:
            void add(const float left, const float right, const float top, const float height, const nk_color color) {
                if (right <= left) return;
                row.push_back({left, top, right - left, height, color});
            }

            void endRow() {
                std::size_t next = 0; // both rows run from left to right
                for (auto& box : row) {
                    while (next < above.size() && above[next].x < box.x) done.push_back(above[next++]);
                    if (next == above.size()) continue;
                    const auto& over = above[next];
                    const bool same = over.x == box.x && over.width == box.width && std::abs(over.y + over.height - box.y) < 0.01f &&
                                      over.color.r == box.color.r && over.color.g == box.color.g && over.color.b == box.color.b &&
                                      over.color.a == box.color.a;
                    if (!same) continue;
                    box.y = over.y;
                    box.height += over.height;
                    ++next;
                }
                done.insert(done.end(), above.begin() + static_cast<std::ptrdiff_t>(next), above.end());
                above = std::move(row);
                row.clear();
            }

            std::vector<MapBox> take() {
                endRow();
                endRow();
                return std::move(done);
            }
        };

        // the chunks that were seen, as one range (so nothing far from them is looked at)
        ChunkRange seenRange(const StarMap& map) {
            ChunkRange all;
            for (const auto& [coord, chunk] : map.getChunks()) {
                if (chunk.seen != 0) all = all.merged({coord, coord});
            }
            return all;
        }

        // north up: the cells' own edges, so the ground slides smoothly under the ship
        void straightGround(Boxes& boxes, Ground& ground, const MapView& view, const sf::FloatRect& part) {
            const float cell = ground.cellSize();
            const auto left = ground.cellOf(part.position.x), right = ground.cellOf(part.position.x + part.size.x);
            const auto middle = view.middle();
            const auto screenX = [&](const int column) { return middle.x + (static_cast<float>(column) * cell - view.center.x) * view.scale; };
            const auto fillRow = [&](const float top, const float height, const int row, const float from, const float to) {
                const nk_color* color = nullptr;
                float start = 0.f;
                for (int column = left; column <= right + 1; ++column) {
                    const auto* here = column <= right ? ground.colorOf(column, row) : nullptr;
                    if (here == color) continue;
                    const float edge = screenX(column);
                    if (color) boxes.add(std::max(start, from), std::min(edge, to), top, height, *color);
                    color = here;
                    start = edge;
                }
                boxes.endRow();
            };
            const float bottom = view.area.position.y + view.area.size.y;
            if (!view.round) {
                for (int row = ground.cellOf(part.position.y); row <= ground.cellOf(part.position.y + part.size.y); ++row) {
                    const float edge = middle.y + (static_cast<float>(row) * cell - view.center.y) * view.scale;
                    const float top = std::max(edge, view.area.position.y);
                    const float end = std::min(edge + cell * view.scale, bottom);
                    if (end > top) fillRow(top, end - top, row, view.area.position.x, view.area.position.x + view.area.size.x);
                }
                return;
            }
            for (float y = view.area.position.y; y < bottom; y += view.pixel) {
                const auto chord = view.rowAt(y + view.pixel / 2.f);
                if (!chord) continue;
                const float world = view.center.y + (y + view.pixel / 2.f - middle.y) / view.scale;
                fillRow(y, view.pixel, ground.cellOf(world), chord->first, chord->second);
            }
        }

        // turned with the ship: every step of the picture looks up the cell under it
        void turnedGround(Boxes& boxes, Ground& ground, const MapView& view) {
            const float step = view.pixel;
            const auto across = sf::Vector2f{step, 0.f}.rotatedBy(view.turn) / view.scale;
            for (float y = view.area.position.y; y < view.area.position.y + view.area.size.y; y += step) {
                const auto chord = view.rowAt(y + step / 2.f);
                if (!chord) continue;
                auto world = view.toWorld({chord->first + step / 2.f, y + step / 2.f});
                const nk_color* color = nullptr;
                float start = chord->first;
                float x = chord->first;
                for (; x < chord->second; x += step) {
                    const auto* here = ground.colorOf(ground.cellOf(world.x), ground.cellOf(world.y));
                    world += across;
                    if (here == color) continue;
                    if (color) boxes.add(start, x, y, step, *color);
                    color = here;
                    start = x;
                }
                if (color) boxes.add(start, std::min(x, chord->second), y, step, *color);
                boxes.endRow();
            }
        }

        // ---- the rest, cut at the map's edge ----

        class Painter {
            const ui::graph::GraphicsContext& canvas;
            const MapView& view;

        public:
            Painter(const ui::graph::GraphicsContext& canvas, const MapView& view) : canvas(canvas), view(view) {}

            void box(float x, float y, float width, float height, const nk_color color) const {
                const float top = std::max(y, view.area.position.y);
                const float bottom = std::min(y + height, view.area.position.y + view.area.size.y);
                if (bottom <= top) return;
                const auto chord = view.rowAt((top + bottom) / 2.f);
                if (!chord) return;
                const float left = std::max(x, chord->first), right = std::min(x + width, chord->second);
                if (right > left) canvas.rect(left, top, right - left, bottom - top, color);
            }

            void disc(const sf::Vector2f at, const float radius, const nk_color color) const {
                if (radius < 1.5f) {
                    box(at.x - 1.f, at.y - 1.f, 2.f, 2.f, color);
                    return;
                }
                const float step = std::clamp(std::round(radius / 6.f), 1.f, 4.f);
                const float reach = std::ceil(radius / step) * step;
                for (float y = -reach; y < reach; y += step) {
                    const float middle = y + step / 2.f;
                    const float square = radius * radius - middle * middle;
                    if (square <= 0.f) continue;
                    const float half = std::max(std::round(std::sqrt(square) / step) * step, step / 2.f);
                    box(at.x - half, at.y + y, 2.f * half, step, color);
                }
            }

            void diamond(const sf::Vector2f at, const float radius, const nk_color color) const {
                const int rows = std::max(1, static_cast<int>(std::round(radius)));
                for (int row = -rows; row <= rows; ++row) {
                    const float half = static_cast<float>(rows - std::abs(row)) + 0.5f;
                    box(at.x - half, at.y + static_cast<float>(row) - 0.5f, 2.f * half, 1.f, color);
                }
            }

            // a circle of dashes
            void dashes(const sf::Vector2f at, const float radius, const nk_color color) const {
                const int count = std::clamp(static_cast<int>(radius * 2.f * std::numbers::pi_v<float> / 9.f), 12, 160);
                for (int i = 0; i < count; ++i) {
                    const auto spot = at + sf::Vector2f{radius, sf::radians(2.f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(count))};
                    box(spot.x - 1.f, spot.y - 1.f, 2.f, 2.f, color);
                }
            }

            // the part of the endless line through `at` along `way` (a unit vector) that is on the map
            void line(const sf::Vector2f at, const sf::Vector2f way, const nk_color color) const {
                float from = -1e9f, to = 1e9f;
                if (view.round) {
                    const auto offset = at - view.middle();
                    const float along = offset.dot(way);
                    const float square = along * along - offset.lengthSquared() + view.radius() * view.radius();
                    if (square <= 0.f) return;
                    from = -along - std::sqrt(square);
                    to = -along + std::sqrt(square);
                } else {
                    const auto cut = [&](const float place, const float speed, const float low, const float high) {
                        if (std::abs(speed) < 1e-5f) return place >= low && place <= high;
                        const float first = (low - place) / speed, second = (high - place) / speed;
                        from = std::max(from, std::min(first, second));
                        to = std::min(to, std::max(first, second));
                        return true;
                    };
                    const auto end = view.area.position + view.area.size;
                    if (!cut(at.x, way.x, view.area.position.x, end.x) || !cut(at.y, way.y, view.area.position.y, end.y)) return;
                }
                if (to <= from) return;
                const auto start = at + way * from, end = at + way * to;
                // straight ones as boxes, on whole pixels
                if (std::abs(way.x) < 1e-5f) canvas.rect(std::floor(at.x), std::min(start.y, end.y), 1.f, to - from, color);
                else if (std::abs(way.y) < 1e-5f) canvas.rect(std::min(start.x, end.x), std::floor(at.y), to - from, 1.f, color);
                else canvas.line(start.x, start.y, end.x, end.y, 1.f, color);
            }
        };

        void drawGrid(const Painter& painter, const MapView& view, const float side, const nk_color color) {
            const auto bounds = view.worldBounds();
            const auto end = bounds.position + bounds.size;
            const auto down = sf::Vector2f{0.f, 1.f}.rotatedBy(-view.turn), across = sf::Vector2f{1.f, 0.f}.rotatedBy(-view.turn);
            for (float x = std::ceil(bounds.position.x / side) * side; x <= end.x; x += side) painter.line(view.toMap({x, view.center.y}), down, color);
            for (float y = std::ceil(bounds.position.y / side) * side; y <= end.y; y += side) painter.line(view.toMap({view.center.x, y}), across, color);
        }

        // Things too small to tell apart are drawn once for each 2 x 2 px they share, so a
        // map zoomed far out costs no more than one close up.
        class SmallDots {
            static constexpr int Most = 5000; // what the UI has room for in a frame, and more than anyone sees
            sf::FloatRect area;
            int columns, rows;
            int count = 0;
            std::vector<bool> taken;

        public:
            explicit SmallDots(const sf::FloatRect& area)
                : area(area), columns(static_cast<int>(area.size.x / 2.f) + 1), rows(static_cast<int>(area.size.y / 2.f) + 1),
                  taken(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows)) {}

            // whether it is the first there
            bool take(const sf::Vector2f at) {
                const int column = static_cast<int>((at.x - area.position.x) / 2.f), row = static_cast<int>((at.y - area.position.y) / 2.f);
                if (column < 0 || row < 0 || column >= columns || row >= rows) return false;
                const auto index = static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column);
                if (taken[index] || count == Most) return false;
                taken[index] = true;
                ++count;
                return true;
            }
        };

        void drawMark(const Painter& painter, const MapView& view, const MapStyle& style, SmallDots& small, const run::MapMark& mark) {
            const auto found = std::ranges::find(style.marks, mark.kind, &std::pair<std::string, MapMarkLook>::first);
            if (found == style.marks.end()) return;
            const auto& look = found->second;
            const auto at = view.toMap(mark.at);
            if (style.pull && mark.pull > 0.f) painter.dashes(at, mark.pull * view.scale, *style.pull);
            const float radius = std::max(look.least * style.markSize, mark.radius * view.scale);
            const auto low = view.area.position - sf::Vector2f{radius, radius}, high = view.area.position + view.area.size + sf::Vector2f{radius, radius};
            if (at.x < low.x || at.y < low.y || at.x > high.x || at.y > high.y) return;
            using Shape = MapMarkLook::Shape;
            switch (look.shape) {
                case Shape::Disc:
                    if (radius < 1.5f && !small.take(at)) return;
                    painter.disc(at, radius, look.color);
                    break;
                case Shape::Dot: {
                    const float half = look.least * style.markSize;
                    painter.box(at.x - half, at.y - half, 2.f * half, 2.f * half, look.color);
                    break;
                }
                case Shape::Diamond: painter.diamond(at, look.least * style.markSize, look.color); break;
                case Shape::Hole:
                    painter.disc(at, radius + 2.f, look.color);
                    painter.disc(at, radius, {0, 0, 0, 255});
                    break;
            }
        }
    }

    std::vector<MapBox> mapGround(const StarMap& map, const ChunkGrid& grid, const MapView& view, const MapStyle& style) {
        const auto seen = seenRange(map);
        if (seen.empty() || view.scale <= 0.f) return {};
        const auto part = grid.boundsOf(seen).findIntersection(view.worldBounds());
        if (!part) return {};
        Ground ground(map, grid, style);
        Boxes boxes;
        if (view.turn == sf::Angle::Zero) straightGround(boxes, ground, view, *part);
        else turnedGround(boxes, ground, view);
        return boxes.take();
    }

    void drawStarMap(const ui::graph::GraphicsContext& canvas, const StarMap& map, const ChunkGrid& grid, const int sectorSide,
                     const MapView& view, const MapStyle& style) {
        if (view.scale <= 0.f || view.area.size.x <= 0.f || view.area.size.y <= 0.f) return;
        for (const auto& box : mapGround(map, grid, view, style)) {
            // Nuklear cuts places and sizes to whole pixels: edges two boxes share are rounded
            // alike here, or a line of the background would show between them
            const float left = std::round(box.x), top = std::round(box.y);
            canvas.rect(left, top, std::round(box.x + box.width) - left, std::round(box.y + box.height) - top, box.color);
        }

        const Painter painter(canvas, view);
        // lines closer than this say nothing
        constexpr float Closest = 14.f;
        const float chunk = grid.size(), sector = chunk * static_cast<float>(sectorSide);
        if (style.grid && chunk * view.scale >= Closest) drawGrid(painter, view, chunk, *style.grid);
        if (style.sectors && sector * view.scale >= Closest) drawGrid(painter, view, sector, *style.sectors);

        // black holes under the rest, then the small things over the rocks
        SmallDots small(view.area);
        const auto bounds = view.worldBounds();
        // a black hole's reach shows from further away than the hole
        constexpr float Furthest = 2100.f;
        const auto range = grid.rangeOf({bounds.position - sf::Vector2f{Furthest, Furthest}, bounds.size + 2.f * sf::Vector2f{Furthest, Furthest}});
        for (const bool pulls : {true, false}) {
            const auto drawAll = [&](const std::vector<run::MapMark>& marks) {
                for (const auto& mark : marks) {
                    if ((mark.pull > 0.f) == pulls) drawMark(painter, view, style, small, mark);
                }
            };
            for (const auto& [coord, seen] : map.getChunks()) {
                if (!seen.marks.empty() && range.contains(coord)) drawAll(seen.marks);
            }
            drawAll(map.getPassing());
        }
    }
}
