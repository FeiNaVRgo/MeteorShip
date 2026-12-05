// The layer above the chunks (SectorMap): sectors planned once, structures kept inside
// their reach, footprints; the rock outlines obstacles are drawn with; and the shipped
// obstacle and structure definitions.

#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "game/Content/DefinitionLoader.h"
#include "game/Content/RockOutline.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Systems/Spatial/SectorMap.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/DataPath.h"

using namespace ms;
using engine::systems::ChunkCoord;
using engine::systems::ChunkRange;
using engine::systems::SectorMap;
using engine::systems::StructurePiece;

namespace {
    constexpr float Size = 100.f;
    constexpr int Side = SectorMap::SectorSide;

    StructurePiece rock(const sf::Vector2f position, const float radius = 10.f) {
        return {.kind = StructurePiece::Kind::Obstacle, .id = "rock", .position = position, .radius = radius};
    }
}

TEST(sectors_are_whole_squares_of_chunks) {
    const SectorMap sectors{engine::systems::ChunkGrid(Size)};
    CHECK((sectors.sectorOf({0, 0}) == ChunkCoord{0, 0}));
    CHECK((sectors.sectorOf({Side - 1, Side}) == ChunkCoord{0, 1}));
    CHECK((sectors.sectorOf({-1, -Side}) == ChunkCoord{-1, -1}));
    CHECK((sectors.sectorOf({-Side - 1, 0}) == ChunkCoord{-2, 0}));
    CHECK((sectors.chunksOf({-1, 2}) == ChunkRange{{-Side, 2 * Side}, {-1, 3 * Side - 1}}));
    // a centre anywhere in the centre area keeps the whole reach in the sector
    const auto area = sectors.centerAreaOf({1, 0});
    for (const auto corner : {area.position, area.position + area.size - sf::Vector2f(0.01f, 0.01f)}) {
        const auto reach = sectors.reachOf(corner);
        CHECK(reach.width() == 2 * SectorMap::StructureReach + 1);
        CHECK((reach.overlap(sectors.chunksOf({1, 0})) == reach));
    }
    // near the sector's edge the reach is cut at it
    CHECK(sectors.reachOf({0.5f * Size, 0.5f * Size}).min.x == 0);
}

TEST(each_sector_is_planned_once) {
    SectorMap sectors{engine::systems::ChunkGrid(Size)};
    int plans = 0;
    const SectorMap::Plan plan = [&](const ChunkCoord, engine::systems::Sector&) { ++plans; };
    // chunks reaching into four sectors
    const auto& first = sectors.planAround({{-1, -1}, {1, 1}}, plan);
    CHECK(first.size() == 4);
    CHECK(plans == 4);
    CHECK(sectors.planAround({{0, 0}, {Side, 0}}, plan).size() == 1); // only (1, 0) is new
    CHECK(plans == 5);
    CHECK(sectors.sectorCount() == 5);
    sectors.clear();
    CHECK(sectors.sectorCount() == 0);
}

TEST(a_structure_keeps_to_its_reach_and_covers_its_footprint) {
    SectorMap sectors{engine::systems::ChunkGrid(Size)};
    // centre in chunk (3, 3) of sector (0, 0): it may reach chunks 1 to 5
    const sf::Vector2f center{3.5f * Size, 3.5f * Size};
    sectors.planAround({{0, 0}, {0, 0}}, [&](const ChunkCoord, engine::systems::Sector& sector) {
        engine::systems::Structure structure{.id = "field", .center = center};
        structure.pieces.push_back(rock(center));
        structure.pieces.push_back(rock({1.5f * Size, 3.5f * Size}));      // chunk 1: in
        structure.pieces.push_back(rock({0.5f * Size, 3.5f * Size}));      // chunk 0: out of reach
        structure.pieces.push_back(rock({5.95f * Size, 3.5f * Size}, 10)); // pokes into chunk 6: out
        structure.pieces.push_back(rock({3.5f * Size, 2.f * Size + 5.f}, 10)); // straddles chunks 1 and 2 in y
        sector.structures.push_back(std::move(structure));
    });
    CHECK(sectors.structureCount() == 1);
    const auto* sector = sectors.find({0, 0});
    CHECK(sector && sector->structures.size() == 1);
    if (!sector || sector->structures.empty()) return;
    const auto& structure = sector->structures.front();
    CHECK(structure.pieces.size() == 3);
    CHECK((structure.footprint == ChunkRange{{1, 1}, {3, 3}}));
    CHECK(sectors.structureAt({2, 2}) == &structure);
    CHECK(sectors.structureAt({4, 3}) == nullptr);
    CHECK(sectors.structureAt({Side + 2, 2}) == nullptr); // that sector isn't planned
}

TEST(a_plan_cant_put_pieces_in_another_sector) {
    SectorMap sectors{engine::systems::ChunkGrid(Size)};
    sectors.planAround({{0, 0}, {0, 0}}, [&](const ChunkCoord, engine::systems::Sector& sector) {
        // a centre the plan put on the sector's edge, pieces over it
        engine::systems::Structure structure{.id = "edge", .center = {7.5f * Size, 3.5f * Size}};
        structure.pieces.push_back(rock({7.5f * Size, 3.5f * Size}));
        structure.pieces.push_back(rock({8.5f * Size, 3.5f * Size}));
        sector.structures.push_back(std::move(structure));
    });
    const auto& structure = sectors.find({0, 0})->structures.front();
    CHECK(structure.pieces.size() == 1);
    CHECK(structure.footprint.max.x == Side - 1);
}

TEST(the_same_seed_makes_the_same_rock) {
    const auto rock = content::rockOutline(42, 50.f, 10, 0.4f);
    CHECK(rock == content::rockOutline(42, 50.f, 10, 0.4f));
    CHECK(rock != content::rockOutline(43, 50.f, 10, 0.4f));
    CHECK(rock.size() == 10);
    for (const auto point : rock) {
        const float distance = point.length();
        CHECK(distance <= 50.f + 0.001f && distance >= 50.f * 0.8f - 0.001f);
    }
    // going round: each corner further round the circle than the last
    for (std::size_t i = 1; i < rock.size(); ++i) {
        CHECK(std::atan2(rock[i].y, rock[i].x) != std::atan2(rock[i - 1].y, rock[i - 1].x));
    }
    CHECK(content::rockOutline(1, 10.f, 1, 0.f).size() == 3); // never fewer than a triangle
}

TEST(shipped_obstacles_and_structures_load) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    const engine::utility::AssetManager assets;
    const content::DefinitionLoader loader{scripts, assets};
    const auto obstacles = loader.loadObstacles();
    std::set<std::string> obstacleIds;
    for (const auto& obstacle : obstacles) obstacleIds.insert(obstacle.id);
    CHECK(obstacleIds.contains("asteroid") && obstacleIds.contains("ore_asteroid"));
    for (const auto& obstacle : obstacles) {
        // what a rock splits into exists, and splitting ends
        if (!obstacle.splitInto.empty()) CHECK(obstacleIds.contains(obstacle.splitInto));
        CHECK(obstacle.splitScale < 1.f);
    }
    const auto structures = loader.loadStructures();
    const auto field = std::ranges::find(structures, std::string("asteroid_field"), &content::StructureDefinition::id);
    CHECK(field != structures.end() && !field->plan.empty());
    // something fits every distance, so every sector picks something (maybe nothing)
    for (int distance = 0; distance < 30; ++distance) {
        CHECK(std::ranges::any_of(structures, [distance](const auto& s) { return s.fits(distance); }));
    }
}
