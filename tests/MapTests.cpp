// The run's map: what has been seen, what was last seen lying where, structures and waypoints
// (run::StarMap), filling it from a world (run::survey), saving it, and the ground as the
// minimap and the map screen draw it (screens::mapGround).

#include "TestFramework.h"
#include "BareWorld.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "engine/ECS/Body.h"
#include "engine/ECS/Transform.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/Saves/Parts.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/Spatial/SectorMap.h"
#include "game/Inventory/Pickup.h"
#include "game/Run/CurrentRun.h"
#include "game/Run/MapSurvey.h"
#include "game/Run/StarMap.h"
#include "game/Screens/StarMapDrawing.h"
#include "game/World/Gravity.h"

using namespace ms;
using engine::spatial::ChunkCoord;
using run::MapMark;
using run::StarMap;

namespace {
    const engine::spatial::ChunkGrid Grid(100.f); // cells of 25

    int cellsSeen(const StarMap& map) {
        int count = 0;
        for (const auto& [coord, chunk] : map.getChunks()) {
            for (int row = 0; row < StarMap::CellSide; ++row) {
                for (int column = 0; column < StarMap::CellSide; ++column) count += chunk.sees(column, row);
            }
        }
        return count;
    }

    std::size_t marksOn(const StarMap& map) {
        std::size_t count = 0;
        for (const auto& [coord, chunk] : map.getChunks()) count += chunk.marks.size();
        return count;
    }

    // how much of the view its ground covers, and whether a point of it is ground
    float areaOf(const std::vector<screens::MapBox>& boxes) {
        float area = 0.f;
        for (const auto& box : boxes) area += box.width * box.height;
        return area;
    }
    bool covers(const std::vector<screens::MapBox>& boxes, const sf::Vector2f at) {
        return std::ranges::any_of(boxes, [&](const screens::MapBox& box) {
            return at.x >= box.x && at.y >= box.y && at.x < box.x + box.width && at.y < box.y + box.height;
        });
    }
}

TEST(the_map_shows_what_was_in_sight) {
    StarMap map;
    CHECK(!map.hasSeen(Grid, {10.f, 10.f}));
    // two chunks, one of them left of 0: the cells whose middle is in sight
    map.reveal(Grid, {{-50.f, 0.f}, {100.f, 50.f}});
    CHECK(cellsSeen(map) == 8 && map.getChunks().size() == 2);
    CHECK(map.hasSeen(Grid, {-40.f, 10.f}) && map.hasSeen(Grid, {40.f, 40.f}));
    CHECK(!map.hasSeen(Grid, {-60.f, 10.f}) && !map.hasSeen(Grid, {60.f, 10.f}) && !map.hasSeen(Grid, {10.f, 60.f}));
    // seen once is seen for good
    map.reveal(Grid, {{300.f, 300.f}, {100.f, 100.f}});
    CHECK(cellsSeen(map) == 24 && map.hasSeen(Grid, {-40.f, 10.f}));
}

TEST(the_map_remembers_what_lay_where_it_was_last_seen) {
    StarMap map;
    const sf::FloatRect here{{0.f, 0.f}, {100.f, 100.f}}, there{{100.f, 0.f}, {100.f, 100.f}};
    map.remember(Grid, here, {{.kind = "asteroid", .at = {20.f, 20.f}}, {.kind = "scrap", .at = {80.f, 80.f}}}, {{.kind = "asteroid", .at = {50.f, 50.f}}});
    CHECK(marksOn(map) == 2 && map.getPassing().size() == 1);
    // out of sight they stay; what moves doesn't
    map.remember(Grid, there, {{.kind = "asteroid", .at = {150.f, 20.f}}}, {});
    CHECK(marksOn(map) == 3 && map.getPassing().empty());
    // back again, and the scrap is gone
    map.remember(Grid, here, {{.kind = "asteroid", .at = {21.f, 20.f}}}, {});
    CHECK(marksOn(map) == 2);
    const auto* chunk = map.find({0, 0});
    CHECK(chunk && chunk->marks.size() == 1 && chunk->marks.front().at.x == 21.f);
}

TEST(a_structure_is_discovered_once) {
    StarMap map;
    CHECK(map.discover({.id = "black_hole", .at = {150.f, 150.f}, .min = {0, 0}, .max = {2, 2}}));
    CHECK(!map.discover({.id = "black_hole", .at = {150.f, 150.f}, .min = {0, 0}, .max = {2, 2}}));
    CHECK(map.discover({.id = "black_hole", .at = {950.f, 150.f}, .min = {9, 1}, .max = {9, 1}}));
    CHECK(map.getLandmarks().size() == 2);
    CHECK(map.find({2, 1})->landmark == 0 && map.find({9, 1})->landmark == 1);
    CHECK(cellsSeen(map) == 0); // found, but not seen all over
}

TEST(waypoints_have_a_name_and_a_colour) {
    StarMap map;
    CHECK(map.addWaypoint({.name = "", .color = "", .at = {1.f, 2.f}}));
    CHECK(map.addWaypoint({.name = "  ", .color = "red", .at = {}}));
    CHECK(map.addWaypoint({.name = "Home", .color = "#6fdc7f", .at = {}}));
    const auto& waypoints = map.getWaypoints();
    CHECK(waypoints[0].name == "Waypoint 1" && waypoints[0].color == run::WaypointColors[0] && waypoints[0].shown);
    CHECK(waypoints[1].name == "Waypoint 2" && waypoints[1].color == run::WaypointColors[1]);
    CHECK(waypoints[2].name == "Home" && waypoints[2].color == "#6fdc7f");
    // too long: cut, and never inside a letter ("é" is two bytes)
    std::string name = std::string(StarMap::LongestName - 1, 'a') + "\xC3\xA9";
    CHECK(map.setWaypoint(2, {.name = name, .color = "#6fdc7f", .at = {}, .shown = false}));
    CHECK(waypoints[2].name == std::string(StarMap::LongestName - 1, 'a') && !waypoints[2].shown);
    CHECK(!map.setWaypoint(3, {}) && !map.removeWaypoint(3));
    CHECK(map.removeWaypoint(0) && waypoints.size() == 2 && waypoints[0].name == "Waypoint 2");
    while (map.addWaypoint({})) {}
    CHECK(waypoints.size() == StarMap::MostWaypoints);
}

TEST(a_saved_run_has_the_same_map) {
    run::CurrentRun run;
    run.map.start = {640.f, 360.f};
    run.map.reveal(Grid, {{-120.f, -80.f}, {300.f, 200.f}});
    run.map.remember(Grid, {{-120.f, -80.f}, {300.f, 200.f}}, {{.kind = "black_hole", .at = {-30.f, 10.f}, .radius = 56.f, .pull = 1400.f}},
                     {{.kind = "asteroid", .at = {10.f, 10.f}}});
    CHECK(run.map.discover({.id = "black_hole", .at = {-30.f, 10.f}, .min = {-2, -1}, .max = {1, 1}}));
    CHECK(run.map.addWaypoint({.name = "Home", .color = "#6fdc7f", .at = {5.f, 6.f}, .shown = false}));

    // as RunSaver lists it
    engine::saves::Parts parts;
    parts.add("map", [&] { return run.map.save(); }, [&](const run::SavedStarMap& saved) { run.map.restore(saved); });
    const auto saved = parts.save();
    const int cells = cellsSeen(run.map);
    run = {};
    CHECK(run.map.getChunks().empty());
    parts.load(saved);
    CHECK(run.map.start == sf::Vector2f(640.f, 360.f) && cellsSeen(run.map) == cells && cells > 0);
    CHECK(marksOn(run.map) == 1 && run.map.getPassing().empty());
    const auto* chunk = run.map.find({-1, 0});
    CHECK(chunk && chunk->landmark == 0 && chunk->marks.size() == 1 && chunk->marks.front().pull == 1400.f);
    CHECK(run.map.getLandmarks().size() == 1 && run.map.getLandmarks().front().id == "black_hole");
    CHECK(run.map.getWaypoints().size() == 1 && run.map.getWaypoints().front().name == "Home" && !run.map.getWaypoints().front().shown);
    // the same map makes the same file, and a run from before there was a map has none of it
    CHECK(parts.save() == saved);
    run = {};
    parts.load(boost::json::object{});
    CHECK(run.map.getChunks().empty() && run.map.getWaypoints().empty());
}

TEST(the_ship_looks_around_for_the_map) {
    test::BareWorld bare;
    auto& ecs = bare.ecs;
    const auto body = [&](const std::string& kind, const sf::Vector2f at, const sf::Vector2f velocity, const bool member) {
        const auto entity = ecs.createEntity();
        ecs.addComponent<engine::ecs::Body>(entity, engine::ecs::Body{.kind = kind});
        ecs.addComponent<engine::ecs::Transform>(entity).setPosition(at);
        ecs.addComponent<engine::physics::Rigidbody>(entity, engine::physics::Rigidbody{.velocity = velocity});
        if (member) ecs.addComponent<engine::spatial::ChunkMember>(entity, engine::spatial::ChunkMember{});
        return entity;
    };
    const auto pickup = [&](const int scrap, const float life, const sf::Vector2f at) {
        const auto entity = ecs.createEntity();
        ecs.addComponent<engine::ecs::Transform>(entity).setPosition(at);
        ecs.addComponent<inventory::Pickup>(entity, inventory::Pickup{.scrap = scrap, .lifeLeft = life});
        return entity;
    };
    (void)body("asteroid", {100.f, 100.f}, {4.f, 3.f}, true);        // drifting: stays
    (void)body("asteroid", {200.f, 100.f}, {90.f, 0.f}, true);       // circling something: passes
    (void)body("rift", {300.f, 100.f}, {}, false);                   // a script's, for a moment: passes
    (void)body("asteroid", {5000.f, 100.f}, {}, true);               // out of sight
    const auto hole = body("black_hole", {400.f, 100.f}, {}, true);
    ecs.addComponent<world::GravityWell>(hole, world::GravityWell{.radius = 56.f, .reach = 1400.f});
    const auto lying = pickup(5, inventory::Pickup::Forever, {100.f, 200.f});
    (void)pickup(5, 12.f, {200.f, 200.f});                           // fades: passes
    (void)pickup(0, inventory::Pickup::Forever, {300.f, 200.f});     // an item

    StarMap map;
    const sf::FloatRect sight{{0.f, 0.f}, {1280.f, 720.f}};
    CHECK(run::survey(bare.world, map, sight).empty());
    CHECK(map.hasSeen(bare.world.getChunks().getGrid(), {600.f, 300.f}) && !map.hasSeen(bare.world.getChunks().getGrid(), {5000.f, 100.f}));
    const auto* chunk = map.find({0, 0});
    CHECK(chunk != nullptr);
    if (!chunk) return;
    const auto count = [&](const std::string_view kind) { return std::ranges::count(chunk->marks, kind, &MapMark::kind); };
    CHECK(count("asteroid") == 1 && count("black_hole") == 1 && count("scrap") == 1 && count("item") == 1 && count("rift") == 0);
    CHECK(map.getPassing().size() == 3);
    const auto found = std::ranges::find(chunk->marks, std::string("black_hole"), &MapMark::kind);
    CHECK(found != chunk->marks.end() && found->radius == 56.f && found->pull == 1400.f);
    // collected since: off the map at the next look, while what is out of sight stays on it
    ecs.getComponent<inventory::Pickup>(lying).taken = true;
    (void)run::survey(bare.world, map, sight);
    CHECK(count("scrap") == 0 && count("item") == 1);
}

TEST(a_structure_is_found_once_a_piece_of_it_is_in_sight) {
    test::BareWorld bare;
    auto& sectors = bare.world.getSectors();
    sectors.planAround({{0, 0}, {0, 0}}, [](const ChunkCoord, engine::spatial::Sector& sector) {
        engine::spatial::Structure structure{.id = "field", .center = {3500.f, 3500.f}};
        for (const float x : {2600.f, 3500.f, 4400.f}) {
            structure.pieces.push_back({.recipe = {.kind = "body", .id = "asteroid", .position = {x, 3500.f}}, .radius = 36.f});
        }
        sector.structures.push_back(std::move(structure));
    });
    StarMap map;
    CHECK(run::survey(bare.world, map, {{0.f, 3200.f}, {1280.f, 720.f}}).empty());
    CHECK((run::survey(bare.world, map, {{1500.f, 3200.f}, {1280.f, 720.f}}) == std::vector<std::string>{"field"}));
    CHECK(run::survey(bare.world, map, {{1600.f, 3200.f}, {1280.f, 720.f}}).empty()); // known by now
    CHECK(map.getLandmarks().size() == 1 && map.getLandmarks().front().at == sf::Vector2f(3500.f, 3500.f));
}

TEST(a_map_view_turns_places_there_and_back) {
    screens::MapView view{.area = {{10.f, 20.f}, {200.f, 200.f}}, .center = {1000.f, 2000.f}, .scale = 0.1f};
    CHECK(view.toMap({1000.f, 2000.f}) == sf::Vector2f(110.f, 120.f) && view.toMap({1100.f, 1900.f}) == sf::Vector2f(120.f, 110.f));
    // flying east: east is up, so north is on the left
    view.turn = sf::degrees(90.f);
    const auto east = view.toMap({1100.f, 2000.f}), north = view.toMap({1000.f, 1900.f});
    CHECK(std::abs(east.x - 110.f) < 0.01f && std::abs(east.y - 110.f) < 0.01f);
    CHECK(std::abs(north.x - 100.f) < 0.01f && std::abs(north.y - 120.f) < 0.01f);
    const auto back = view.toWorld(view.toMap({1234.f, 1890.f}));
    CHECK((back - sf::Vector2f(1234.f, 1890.f)).length() < 0.1f);
    // a round one ends at its circle
    view.round = true;
    CHECK(!view.rowAt(19.f) && view.rowAt(120.f) && view.rowAt(120.f)->first == 10.f && view.rowAt(120.f)->second == 210.f);
    CHECK(view.rowAt(30.f) && view.rowAt(30.f)->first > 60.f);
}

TEST(the_ground_is_what_was_seen_wherever_the_map_looks) {
    StarMap map;
    map.reveal(Grid, {{-100.f, -100.f}, {200.f, 200.f}}); // four chunks around (0, 0)
    screens::MapStyle style;
    style.seen = {10, 20, 30, 255};
    screens::MapView view{.area = {{0.f, 0.f}, {200.f, 200.f}}, .center = {0.f, 0.f}, .scale = 0.5f};
    const auto straight = screens::mapGround(map, Grid, view, style);
    CHECK(straight.size() == 1 && straight.front().x == 50.f && straight.front().width == 100.f && straight.front().height == 100.f);
    // turned, it covers as much
    view.turn = sf::degrees(45.f);
    const auto turned = screens::mapGround(map, Grid, view, style);
    CHECK(std::abs(areaOf(turned) - 10000.f) < 500.f);
    CHECK(covers(turned, {100.f, 35.f}) && !covers(turned, {55.f, 55.f})); // a corner is at the top now
    // and a round map keeps it in its circle
    view.turn = {};
    view.round = true;
    view.scale = 2.f;
    const auto round = screens::mapGround(map, Grid, view, style);
    CHECK(std::abs(areaOf(round) - 31416.f) < 700.f && !covers(round, {5.f, 5.f}) && covers(round, {100.f, 5.f}));
    // somewhere nobody has been
    view.center = {5000.f, 0.f};
    CHECK(screens::mapGround(map, Grid, view, style).empty());
    // under a structure it has the structure's colour
    CHECK(map.discover({.id = "field", .at = {50.f, 50.f}, .min = {0, 0}, .max = {0, 0}}));
    style.regions = {{"field", {200, 100, 0, 255}}};
    view = {.area = {{0.f, 0.f}, {200.f, 200.f}}, .center = {0.f, 0.f}, .scale = 0.5f};
    const auto tinted = screens::mapGround(map, Grid, view, style);
    const auto field = std::ranges::find_if(tinted, [](const screens::MapBox& box) { return box.color.r == 200; });
    CHECK(field != tinted.end() && field->x == 100.f && field->y == 100.f && field->width == 50.f && field->height == 50.f);
    CHECK(areaOf(tinted) == 10000.f);
}
