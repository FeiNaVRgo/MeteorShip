// The layer above the chunks (SectorMap): sectors planned once, structures kept inside
// their reach, footprints; a gravity well's pull; the bodies registry and reading Lua
// tables as data; and the shipped body kinds and structures.

#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "game/World/Gravity.h"
#include "game/Content/DefinitionLoader.h"
#include "game/World/BodyRegistry.h"
#include "engine/Scripting/LuaJson.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Spatial/SectorMap.h"
#include "engine/Assets/AssetManager.h"
#include "engine/Files/DataPath.h"

using namespace ms;
using engine::spatial::ChunkCoord;
using engine::spatial::ChunkRange;
using engine::spatial::SectorMap;
using engine::spatial::StructurePiece;

namespace {
    constexpr float Size = 100.f;
    constexpr int Side = SectorMap::DefaultSectorSide;

    StructurePiece rock(const sf::Vector2f position, const float radius = 10.f) {
        return {.recipe = {.kind = "body", .id = "rock", .position = position}, .radius = radius};
    }
}

TEST(sectors_are_whole_squares_of_chunks) {
    const SectorMap sectors{engine::spatial::ChunkGrid(Size)};
    CHECK((sectors.sectorOf({0, 0}) == ChunkCoord{0, 0}));
    CHECK((sectors.sectorOf({Side - 1, Side}) == ChunkCoord{0, 1}));
    CHECK((sectors.sectorOf({-1, -Side}) == ChunkCoord{-1, -1}));
    CHECK((sectors.sectorOf({-Side - 1, 0}) == ChunkCoord{-2, 0}));
    CHECK((sectors.chunksOf({-1, 2}) == ChunkRange{{-Side, 2 * Side}, {-1, 3 * Side - 1}}));
    // a centre anywhere in the centre area keeps the whole reach in the sector
    const auto area = sectors.centerAreaOf({1, 0});
    for (const auto corner : {area.position, area.position + area.size - sf::Vector2f(0.01f, 0.01f)}) {
        const auto reach = sectors.reachOf(corner);
        CHECK(reach.width() == 2 * sectors.getStructureReach() + 1);
        CHECK((reach.overlap(sectors.chunksOf({1, 0})) == reach));
    }
    // near the sector's edge the reach is cut at it
    CHECK(sectors.reachOf({0.5f * Size, 0.5f * Size}).min.x == 0);
}

TEST(each_sector_is_planned_once) {
    SectorMap sectors{engine::spatial::ChunkGrid(Size)};
    int plans = 0;
    const SectorMap::Plan plan = [&](const ChunkCoord, engine::spatial::Sector&) { ++plans; };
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
    SectorMap sectors{engine::spatial::ChunkGrid(Size)};
    // centre in chunk (3, 3) of sector (0, 0): it may reach chunks 1 to 5
    const sf::Vector2f center{3.5f * Size, 3.5f * Size};
    sectors.planAround({{0, 0}, {0, 0}}, [&](const ChunkCoord, engine::spatial::Sector& sector) {
        engine::spatial::Structure structure{.id = "field", .center = center};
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
    SectorMap sectors{engine::spatial::ChunkGrid(Size)};
    sectors.planAround({{0, 0}, {0, 0}}, [&](const ChunkCoord, engine::spatial::Sector& sector) {
        // a centre the plan put on the sector's edge, pieces over it
        engine::spatial::Structure structure{.id = "edge", .center = {7.5f * Size, 3.5f * Size}};
        structure.pieces.push_back(rock({7.5f * Size, 3.5f * Size}));
        structure.pieces.push_back(rock({8.5f * Size, 3.5f * Size}));
        sector.structures.push_back(std::move(structure));
    });
    const auto& structure = sectors.find({0, 0})->structures.front();
    CHECK(structure.pieces.size() == 1);
    CHECK(structure.footprint.max.x == Side - 1);
}

TEST(shipped_bodies_and_structures_load) {
    engine::files::initDataRoot();
    engine::scripting::ScriptManager scripts;
    world::installBodyRegistry(scripts.state());
    // the game binds GravityWell in full (lua_component_bind); this is what the kinds use
    scripts.state().new_usertype<world::GravityWell>("GravityWell", sol::constructors<sol::types<>>(),
        "strength", &world::GravityWell::strength, "radius", &world::GravityWell::radius,
        "reach", &world::GravityWell::reach, "falloff", &world::GravityWell::falloff,
        "enemies_only", &world::GravityWell::enemiesOnly);
    engine::assets::AssetManager assets;
    const content::DefinitionLoader loader{scripts, assets};
    const auto kinds = loader.loadBodies();
    const std::set<std::string> ids(kinds.begin(), kinds.end());
    // what the structures and rocks.lua's splitting ask for
    // (and Cosmic's hexagon, for the rift)
    for (const char* id : {"asteroid", "ore_asteroid", "black_hole", "quasar", "starved_hole", "rift"}) CHECK(ids.contains(id));
    const sol::table defined = scripts.state()["bodies"]["kinds"];
    for (const auto& id : kinds) {
        const sol::table kind = defined[id];
        CHECK(kind["make"].get_type() == sol::type::function);
        CHECK(kind.get_or("radius", 1.0) > 0.0);
    }
    // a black hole kind gives its pull for laying out orbits
    const sol::protected_function gravity = defined["black_hole"]["gravity"];
    const auto made = gravity(1.5);
    CHECK(made.valid());
    const world::GravityWell well = made.get<world::GravityWell>();
    CHECK(well.radius > 0.f && well.reach > well.radius && well.orbitSpeed(well.radius * 4.f) > 0.f);
    // the rift is the only one that leaves the ship alone
    for (const char* id : {"black_hole", "quasar", "starved_hole", "rift"}) {
        const sol::protected_function pull = defined[id]["gravity"];
        CHECK(pull(1.0).get<world::GravityWell>().enemiesOnly == (std::string(id) == "rift"));
    }

    const auto structures = loader.loadStructures();
    for (const char* id : {"asteroid_field", "black_hole"}) {
        const auto found = std::ranges::find(structures, std::string(id), &content::StructureDefinition::id);
        CHECK(found != structures.end() && !found->plan.empty());
    }
    // something fits every distance, so every sector picks something (maybe nothing)
    for (int distance = 0; distance < 30; ++distance) {
        CHECK(std::ranges::any_of(structures, [distance](const auto& s) { return s.fits(distance); }));
    }
}

TEST(bodies_define_checks_the_kind) {
    engine::scripting::ScriptManager scripts;
    world::installBodyRegistry(scripts.state());
    auto& lua = scripts.state();
    CHECK(lua.safe_script("bodies.define('pebble', { radius = 4, make = function(body) end })", sol::script_pass_on_error).valid());
    CHECK(lua["bodies"]["kinds"]["pebble"]["id"].get<std::string>() == "pebble");
    CHECK(!lua.safe_script("bodies.define('nothing', { radius = 4 })", sol::script_pass_on_error).valid());
    CHECK(!lua.safe_script("bodies.define('flat', { radius = 0, make = function() end })", sol::script_pass_on_error).valid());
    CHECK(!lua.safe_script("bodies.define(7, { make = function() end })", sol::script_pass_on_error).valid());
    // installing again keeps what was defined
    world::installBodyRegistry(lua);
    CHECK(lua["bodies"]["kinds"]["pebble"].get_type() == sol::type::table);
}

TEST(a_lua_table_reads_as_json) {
    sol::state lua;
    const sol::object effects = lua.safe_script(R"(
        return { death = { { sound = "explosion", volume = 0.3 }, { sprite = "Explosion", scale = 1.5 } }, spawn = {} }
    )");
    const auto json = engine::scripting::toJson(effects, "effects");
    CHECK(json.is_object());
    const auto& death = json.at("death");
    CHECK(death.is_array() && death.as_array().size() == 2);
    CHECK(death.as_array()[0].at("sound").as_string() == "explosion");
    CHECK(std::abs(death.as_array()[0].at("volume").as_double() - 0.3) < 1e-9);
    CHECK(death.as_array()[1].at("scale").as_double() == 1.5);
    CHECK(json.at("spawn").is_array() && json.at("spawn").as_array().empty()); // empty reads as a list
    const sol::object whole = lua.safe_script("return { count = 3 }");
    CHECK(engine::scripting::toJson(whole, "x").at("count").is_int64());
    bool refused = false;
    try {
        const sol::object function = lua.safe_script("return { f = function() end }");
        (void)engine::scripting::toJson(function, "x");
    } catch (const std::runtime_error&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(a_gravity_well_pulls_harder_closer_and_nothing_past_its_reach) {
    const world::GravityWell well{.strength = 800.f, .radius = 50.f, .reach = 1000.f, .falloff = 1.f};
    CHECK(std::abs(well.pullAt(50.f) - 800.f) < 0.01f);
    CHECK(std::abs(well.pullAt(10.f) - 800.f) < 0.01f);  // no stronger inside the body
    CHECK(std::abs(well.pullAt(500.f) - 80.f) < 0.01f);  // 1/r
    CHECK(well.pullAt(700.f) < well.pullAt(500.f));
    // fades out over the last quarter, smoothly down to nothing
    CHECK(std::abs(well.pullAt(750.f) - 800.f * 50.f / 750.f) < 0.01f);
    CHECK(well.pullAt(900.f) > 0.f && well.pullAt(900.f) < 800.f * 50.f / 900.f);
    CHECK(well.pullAt(999.f) < 0.1f);
    CHECK(well.pullAt(1000.f) == 0.f && well.pullAt(5000.f) == 0.f);
    const world::GravityWell steep{.strength = 800.f, .radius = 50.f, .reach = 1000.f, .falloff = 2.f};
    CHECK(std::abs(steep.pullAt(500.f) - 8.f) < 0.01f); // 1/r²
    // in a flat world a circle takes the same speed at every distance
    CHECK(std::abs(well.orbitSpeed(200.f) - well.orbitSpeed(600.f)) < 0.01f);
    CHECK(std::abs(well.orbitSpeed(200.f) - std::sqrt(800.f * 50.f)) < 0.01f);
}

TEST(a_sector_map_takes_its_own_sizes) {
    const SectorMap sectors{engine::spatial::ChunkGrid(Size), 4, 1};
    CHECK(sectors.getSectorSide() == 4 && sectors.getStructureReach() == 1);
    CHECK((sectors.sectorOf({3, 4}) == ChunkCoord{0, 1}));
    CHECK((sectors.reachOf({250.f, 250.f}) == ChunkRange{{1, 1}, {3, 3}}));
    // a reach that wouldn't leave a centre area inside the sector is cut down
    const SectorMap tight{engine::spatial::ChunkGrid(Size), 4, 5};
    CHECK(tight.getStructureReach() == 1);
}
