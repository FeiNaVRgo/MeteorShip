#ifndef METEORSHIP_STARMAP_H
#define METEORSHIP_STARMAP_H

// The map of a run: where the ship has been, what was last seen lying there, the structures
// it came across, and the waypoints the player put down. It is plain data that the run keeps
// (CurrentRun::map) and saves (RunSaver); Run/MapSurvey.h fills it from the world, and the
// minimap and the map screen draw it (Screens/StarMapDrawing.h, scripts/lua/ui/parts/map_parts.lua).
//
// Space is cut into the world's chunks, and each chunk into CellSide x CellSide cells that
// have been seen or not. What lies in a chunk is remembered as it was when it was last in
// sight, so the map still shows it once the chunk is unloaded.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Spatial/ChunkGrid.h"

namespace ms::run {
    // something lying in space, as it was last seen
    struct MapMark {
        std::string kind;   // a body's kind ("asteroid"), or "scrap" or "item"
        sf::Vector2f at;
        float radius = 0.f; // px it reaches
        float pull = 0.f;   // px its gravity reaches; 0 for none
    };

    // a structure the ship came across (assets/structures, by its id)
    struct MapLandmark {
        std::string id;
        sf::Vector2f at;
        engine::spatial::ChunkCoord min, max; // the chunks it covers
    };

    // the colours a waypoint can have; new ones take them in turn
    inline constexpr std::array<std::string_view, 8> WaypointColors{"#ffb347", "#7ff3ff", "#6fdc7f", "#ff5f7a",
                                                                   "#b48cff", "#ffd84a", "#4fa8ff", "#f6f1e4"};

    // a place the player marked
    struct Waypoint {
        std::string name;
        std::string color; // "#rrggbb"
        sf::Vector2f at;
        bool shown = true; // on the minimap and in space; the map screen always shows it
    };

    // the map as a saved run keeps it
    struct SavedStarMap {
        struct Chunk {
            engine::spatial::ChunkCoord coord;
            std::uint32_t seen = 0;
            std::vector<MapMark> marks;
        };
        sf::Vector2f start;
        std::vector<Chunk> chunks;
        std::vector<MapLandmark> landmarks;
        std::vector<Waypoint> waypoints;
    };

    class StarMap {
    public:
        static constexpr int CellSide = 4; // cells across a chunk
        static constexpr std::size_t MostWaypoints = 64;
        static constexpr std::size_t LongestName = 24; // a waypoint's, in bytes

        struct Chunk {
            std::uint32_t seen = 0;     // a bit per cell, row by row from the top left
            int landmark = -1;          // which of the landmarks covers it; -1 for none
            std::vector<MapMark> marks; // what was last seen lying in it

            [[nodiscard]] bool sees(const int column, const int row) const {
                return (seen >> static_cast<unsigned>(row * CellSide + column) & 1u) != 0;
            }
        };
        using Chunks = std::unordered_map<engine::spatial::ChunkCoord, Chunk, engine::spatial::ChunkCoordHash>;

    private:
        Chunks chunks;
        std::vector<MapLandmark> landmarks;
        std::vector<Waypoint> waypoints;
        std::vector<MapMark> passing;

        // the chunks a landmark covers point at it
        void cover(std::size_t landmark);

    public:
        sf::Vector2f start; // where the run started: the middle of the map's coordinates

        // ---- what the survey found (MapSurvey.h) ----

        // the cells whose middle is in `sight` have been seen from now on
        void reveal(const engine::spatial::ChunkGrid& grid, const sf::FloatRect& sight);
        // What lies in `sight` now, in place of what was remembered there. `lying` stays where
        // it is and is remembered; `moving` is only known while it is in sight.
        void remember(const engine::spatial::ChunkGrid& grid, const sf::FloatRect& sight, std::vector<MapMark> lying,
                      std::vector<MapMark> moving);
        // false, changing nothing, for one that is on the map already
        bool discover(MapLandmark landmark);

        [[nodiscard]] const Chunks& getChunks() const { return chunks; }
        [[nodiscard]] const Chunk* find(engine::spatial::ChunkCoord coord) const;
        [[nodiscard]] bool hasSeen(const engine::spatial::ChunkGrid& grid, sf::Vector2f position) const;
        [[nodiscard]] const std::vector<MapLandmark>& getLandmarks() const { return landmarks; }
        // what is in sight and doesn't stay put (rocks circling a black hole, loot that fades)
        [[nodiscard]] const std::vector<MapMark>& getPassing() const { return passing; }

        // ---- the player's waypoints, in the order they were added ----

        [[nodiscard]] const std::vector<Waypoint>& getWaypoints() const { return waypoints; }
        // false when there are MostWaypoints already. An empty name becomes "Waypoint 3", and
        // anything that is no colour the next of WaypointColors.
        bool addWaypoint(Waypoint waypoint);
        // false for one there isn't
        bool setWaypoint(std::size_t index, Waypoint waypoint);
        bool removeWaypoint(std::size_t index);

        // ---- saving ----

        [[nodiscard]] SavedStarMap save() const;
        void restore(const SavedStarMap& saved);
    };
}

#endif //METEORSHIP_STARMAP_H
