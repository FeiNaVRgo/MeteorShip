#include "game/Run/StarMap.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace ms::run {
    using engine::spatial::ChunkCoord;
    using engine::spatial::ChunkGrid;
    using engine::spatial::ChunkRange;

    namespace {
        bool isColor(const std::string_view text) {
            return text.size() == 7 && text.front() == '#' && text.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string_view::npos;
        }

        // a waypoint as the map keeps it: its name never empty and never longer than it is
        // shown, and a colour that is one
        void tidy(Waypoint& waypoint, const std::size_t number) {
            if (!isColor(waypoint.color)) waypoint.color = WaypointColors[(number - 1) % WaypointColors.size()];
            auto& name = waypoint.name;
            if (name.size() > StarMap::LongestName) {
                // cut between letters, not inside one (UTF-8)
                std::size_t end = StarMap::LongestName;
                while (end > 0 && (static_cast<unsigned char>(name[end]) & 0xC0u) == 0x80u) --end;
                name.resize(end);
            }
            if (name.find_first_not_of(' ') == std::string::npos) name = std::format("Waypoint {}", number);
        }
    }

    void StarMap::cover(const std::size_t landmark) {
        const auto& [id, at, min, max] = landmarks[landmark];
        ChunkRange{min, max}.forEach([&](const ChunkCoord coord) { chunks[coord].landmark = static_cast<int>(landmark); });
    }

    void StarMap::reveal(const ChunkGrid& grid, const sf::FloatRect& sight) {
        const float cell = grid.size() / static_cast<float>(CellSide);
        grid.rangeOf(sight).forEach([&](const ChunkCoord coord) {
            const auto corner = grid.boundsOf(coord).position;
            std::uint32_t seen = 0;
            for (int row = 0; row < CellSide; ++row) {
                for (int column = 0; column < CellSide; ++column) {
                    const sf::Vector2f middle{corner.x + (static_cast<float>(column) + 0.5f) * cell,
                                              corner.y + (static_cast<float>(row) + 0.5f) * cell};
                    if (sight.contains(middle)) seen |= 1u << static_cast<unsigned>(row * CellSide + column);
                }
            }
            if (seen != 0) chunks[coord].seen |= seen;
        });
    }

    void StarMap::remember(const ChunkGrid& grid, const sf::FloatRect& sight, std::vector<MapMark> lying, std::vector<MapMark> moving) {
        grid.rangeOf(sight).forEach([&](const ChunkCoord coord) {
            if (const auto found = chunks.find(coord); found != chunks.end()) {
                std::erase_if(found->second.marks, [&](const MapMark& mark) { return sight.contains(mark.at); });
            }
        });
        for (auto& mark : lying) chunks[grid.coordOf(mark.at)].marks.push_back(std::move(mark));
        passing = std::move(moving);
    }

    bool StarMap::discover(MapLandmark landmark) {
        // a run's structures each have a centre of their own
        const bool known = std::ranges::any_of(landmarks, [&](const MapLandmark& other) {
            return other.id == landmark.id && (other.at - landmark.at).lengthSquared() < 1.f;
        });
        if (known) return false;
        landmarks.push_back(std::move(landmark));
        cover(landmarks.size() - 1);
        return true;
    }

    const StarMap::Chunk* StarMap::find(const ChunkCoord coord) const {
        const auto found = chunks.find(coord);
        return found == chunks.end() ? nullptr : &found->second;
    }

    bool StarMap::hasSeen(const ChunkGrid& grid, const sf::Vector2f position) const {
        const auto coord = grid.coordOf(position);
        const auto* chunk = find(coord);
        if (!chunk) return false;
        const auto inside = (position - grid.boundsOf(coord).position) * (static_cast<float>(CellSide) / grid.size());
        return chunk->sees(std::clamp(static_cast<int>(inside.x), 0, CellSide - 1), std::clamp(static_cast<int>(inside.y), 0, CellSide - 1));
    }

    bool StarMap::addWaypoint(Waypoint waypoint) {
        if (waypoints.size() >= MostWaypoints) return false;
        tidy(waypoint, waypoints.size() + 1);
        waypoints.push_back(std::move(waypoint));
        return true;
    }

    bool StarMap::setWaypoint(const std::size_t index, Waypoint waypoint) {
        if (index >= waypoints.size()) return false;
        tidy(waypoint, index + 1);
        waypoints[index] = std::move(waypoint);
        return true;
    }

    bool StarMap::removeWaypoint(const std::size_t index) {
        if (index >= waypoints.size()) return false;
        waypoints.erase(waypoints.begin() + static_cast<std::ptrdiff_t>(index));
        return true;
    }

    SavedStarMap StarMap::save() const {
        SavedStarMap saved{.start = start, .chunks = {}, .landmarks = landmarks, .waypoints = waypoints};
        for (const auto& [coord, chunk] : chunks) {
            // one a landmark covers but that was never seen comes back with the landmark
            if (chunk.seen != 0 || !chunk.marks.empty()) saved.chunks.push_back({.coord = coord, .seen = chunk.seen, .marks = chunk.marks});
        }
        // the same map makes the same file
        std::ranges::sort(saved.chunks, {}, &SavedStarMap::Chunk::coord);
        return saved;
    }

    void StarMap::restore(const SavedStarMap& saved) {
        *this = {};
        start = saved.start;
        for (const auto& [coord, seen, marks] : saved.chunks) chunks[coord] = {.seen = seen, .landmark = -1, .marks = marks};
        for (const auto& landmark : saved.landmarks) (void)discover(landmark);
        for (const auto& waypoint : saved.waypoints) (void)addWaypoint(waypoint);
    }
}
