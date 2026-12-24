// installMapApi: see lua_map_bindings.h
#include "game/Scenes/lua_map_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/World.h"
#include "game/Screens/StarMapDrawing.h"
#include "ui/Graph/Graphics.h"
#include "ui/Lua/lua_ui_bindings.h"

namespace ms::scenes {
    namespace {
        using screens::MapMarkLook;
        using screens::MapStyle;
        using screens::MapView;
        using ui::lua::colorArg;

        constexpr nk_color White{255, 255, 255, 255};

        // what Lua gives of a waypoint, over what it was
        void readWaypoint(const sol::table& given, run::Waypoint& waypoint) {
            waypoint.name = given.get_or("name", waypoint.name);
            waypoint.color = given.get_or("color", waypoint.color);
            waypoint.at = {given.get_or("x", waypoint.at.x), given.get_or("y", waypoint.at.y)};
            waypoint.shown = given.get_or("shown", waypoint.shown);
        }

        std::optional<nk_color> maybeColor(const sol::object& value) {
            if (value.get_type() != sol::type::number && value.get_type() != sol::type::string) return std::nullopt;
            return colorArg(value, White);
        }

        MapMarkLook::Shape shapeNamed(const std::string& name) {
            using Shape = MapMarkLook::Shape;
            if (name == "dot") return Shape::Dot;
            if (name == "diamond") return Shape::Diamond;
            if (name == "disc") return Shape::Disc;
            if (name == "hole") return Shape::Hole;
            throw std::runtime_error("run.map.draw: \"" + name + "\" is no shape (dot, diamond, disc or hole)");
        }

        // { x, y, w, h, center_x, center_y, scale, turn, round, pixel }
        MapView readView(const sol::table& given) {
            return {.area = {{given.get_or("x", 0.f), given.get_or("y", 0.f)}, {given.get_or("w", 0.f), given.get_or("h", 0.f)}},
                    .center = {given.get_or("center_x", 0.f), given.get_or("center_y", 0.f)},
                    .scale = given.get_or("scale", 0.05f),
                    .turn = sf::degrees(given.get_or("turn", 0.f)),
                    .round = given.get_or("round", false),
                    .pixel = std::max(1.f, given.get_or("pixel", 2.f))};
        }

        // { seen, regions = { <structure> = colour }, marks = { <kind> = { shape, color, least } },
        //   pull, grid, sectors, mark_size }
        MapStyle readStyle(const sol::table& given) {
            MapStyle style{.seen = colorArg(given["seen"], {}),
                           .regions = {},
                           .marks = {},
                           .pull = maybeColor(given["pull"]),
                           .grid = maybeColor(given["grid"]),
                           .sectors = maybeColor(given["sectors"]),
                           .markSize = given.get_or("mark_size", 1.f)};
            if (const sol::optional<sol::table> regions = given["regions"]) {
                for (const auto& [id, color] : *regions) style.regions.emplace_back(id.as<std::string>(), colorArg(color, White));
            }
            if (const sol::optional<sol::table> marks = given["marks"]) {
                for (const auto& [kind, look] : *marks) {
                    const auto table = look.as<sol::table>();
                    style.marks.emplace_back(kind.as<std::string>(), MapMarkLook{.shape = shapeNamed(table.get_or<std::string>("shape", "disc")),
                                                                                 .color = colorArg(table["color"], White),
                                                                                 .least = table.get_or("least", 1.f)});
                }
            }
            return style;
        }
    }

    void installMapApi(sol::state& lua, sol::table& api, run::CurrentRun& run, engine::World& world) {
        auto map = lua.create_table();
        map.set_function("show", [&run](const bool shown) { run.mapOpen = shown; });
        map.set_function("add", [&run](const sol::table& given) -> sol::optional<std::size_t> {
            run::Waypoint waypoint;
            readWaypoint(given, waypoint);
            if (!run.map.addWaypoint(std::move(waypoint))) return sol::nullopt;
            return run.map.getWaypoints().size();
        });
        map.set_function("set", [&run](const std::size_t index, const sol::table& given) {
            if (index < 1 || index > run.map.getWaypoints().size()) return false;
            auto waypoint = run.map.getWaypoints()[index - 1];
            readWaypoint(given, waypoint);
            return run.map.setWaypoint(index - 1, std::move(waypoint));
        });
        map.set_function("remove", [&run](const std::size_t index) { return index >= 1 && run.map.removeWaypoint(index - 1); });
        auto colors = lua.create_table();
        for (const auto color : run::WaypointColors) colors.add(std::string(color));
        map["colors"] = colors;
        map.set_function("seen", [&run, &world](const float x, const float y) { return run.map.hasSeen(world.getChunks().getGrid(), {x, y}); });
        map.set_function("draw", [&run, &world](const ui::graph::GraphicsContext* g, const sol::table& view, const sol::table& style) {
            if (!g || !g->live) throw std::runtime_error("a canvas can only be drawn on while its onDraw runs");
            drawStarMap(*g, run.map, world.getChunks().getGrid(), world.getSectors().getSectorSide(), readView(view), readStyle(style));
        });
        api["map"] = map;
    }
}
