#include "game/Screens/DebugOverlay.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/RenderWindow.hpp>
#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/ECS/World.h"
#include "engine/Core/Log.h"
#include "game/Enemies/Enemy.h"
#include "game/Combat/Projectile.h"
#include "ui/Graph/Model.h"

namespace ms::screens {
    namespace {
        // how many of the slowest systems the overlay lists
        constexpr std::size_t SlowestShown = 5;

        // "BehaviorSystem" -> "Behavior"
        std::string_view shortName(std::string_view name) {
            if (name.ends_with("System") && name.size() > 6) name.remove_suffix(6);
            return name;
        }

        // a tag for each chunk on screen: its coordinates, state, generator and counts
        void writeTags(const ui::graph::TableWriter& out, engine::World& world, const sf::RenderWindow& window) {
            const auto& index = world.getSpatialIndex();
            const auto& chunks = world.getChunks();
            const auto& camera = world.getCamera();
            const auto visible = engine::core::visibleArea(camera);
            const auto tags = out.table("tags");
            int count = 0;
            index.forEachChunk([&](const engine::spatial::ChunkCoord coord, const engine::spatial::Quadtree& tree) {
                const auto shown = index.grid().boundsOf(coord).findIntersection(visible);
                if (!shown) return;
                const auto corner = sf::Vector2f(window.mapCoordsToPixel(shown->position, camera));
                std::string text = std::format("({}, {})", coord.x, coord.y);
                if (const auto* chunk = chunks.find(coord)) {
                    text += std::format(" {} {}", engine::spatial::nameOf(chunk->state),
                                        chunk->generator.empty() ? std::string("(none)") : chunk->generator);
                    if (const auto members = chunks.memberCount(world.getECS(), coord)) {
                        text += std::format(", {} members", members);
                    }
                    if (world.getSectors().structureAt(coord)) {
                        text += ", structure";
                    } else if (chunks.groupOf(coord)) {
                        text += ", grouped";
                    }
                }
                text += std::format(", {} indexed", tree.queryAll().size());
                const auto tag = tags.item(++count);
                tag.number("x", corner.x + 4.f);
                tag.number("y", corner.y + 4.f);
                tag.text("text", text);
            });
            tags.resize(count);
        }

        // a chunk as a letter: a(ctive), l(oaded), q(ueued), s(tored), or . for nothing
        char cellOf(const engine::spatial::ChunkMap& chunks, const engine::spatial::ChunkCoord coord) {
            if (const auto state = chunks.stateOf(coord)) {
                switch (*state) {
                    case engine::spatial::ChunkState::Active: return 'a';
                    case engine::spatial::ChunkState::Loaded: return 'l';
                    case engine::spatial::ChunkState::Queued: return 'q';
                }
            }
            return chunks.store().contains(coord) ? 's' : '.';
        }

        void writeBox(const ui::graph::TableWriter& box, const int x, const int y, const int w, const int h) {
            box.integer("x", x);
            box.integer("y", y);
            box.integer("w", w);
            box.integer("h", h);
        }

        // every chunk around the view and its state, as cells counted from the top-left corner
        void writeMap(const ui::graph::TableWriter& out, const engine::spatial::ChunkMap& chunks) {
            // the unload ring and one more, so the unloaded edge shows
            const auto range = chunks.unloadRing().grown(1);
            if (range.empty()) {
                out.clear("map");
                return;
            }
            const auto map = out.table("map");
            map.integer("columns", range.width());
            map.integer("rows", range.height());
            std::string cells;
            cells.reserve(range.count());
            range.forEach([&](const engine::spatial::ChunkCoord coord) { cells += cellOf(chunks, coord); });
            map.text("cells", cells);
            const auto view = chunks.viewRange();
            writeBox(map.table("view"), view.min.x - range.min.x, view.min.y - range.min.y, view.width(), view.height());
            const auto groups = map.table("groups");
            int count = 0;
            chunks.forEachGroup([&](const engine::spatial::ChunkRange& group) {
                if (const auto shown = group.overlap(range); !shown.empty()) {
                    writeBox(groups.item(++count), shown.min.x - range.min.x, shown.min.y - range.min.y, shown.width(), shown.height());
                }
            });
            groups.resize(count);
            if (const auto origin = chunks.getOrigin(); range.contains(origin)) {
                const auto at = map.table("origin");
                at.integer("x", origin.x - range.min.x);
                at.integer("y", origin.y - range.min.y);
            } else {
                map.clear("origin");
            }
        }
    }

    void DebugOverlay::addStep(engine::World& world) {
        float step = 0.f;
        std::size_t index = 0;
        world.getECS().forEachSystemTime([&](const std::string_view name, const float seconds) {
            if (index == systemTimes.size()) {
                systemNames.push_back(shortName(name));
                systemTimes.emplace_back();
            }
            systemTimes[index++].add(seconds);
            step += seconds;
        });
        stepTime.add(step);
    }

    void DebugOverlay::write(const sol::table& model, engine::World& world, const sf::RenderWindow& window) const {
        if (!model.valid()) return;
        auto& ecs = world.getECS();
        const auto& chunks = world.getChunks();
        std::vector<std::pair<std::string_view, float>> slowest;
        for (std::size_t i = 0; i < systemTimes.size(); ++i) slowest.emplace_back(systemNames[i], systemTimes[i].get());
        std::ranges::sort(slowest, std::ranges::greater{}, &std::pair<std::string_view, float>::second);
        if (slowest.size() > SlowestShown) slowest.resize(SlowestShown);

        lua_State* lua = model.lua_state();
        const int top = lua_gettop(lua);
        model.push();
        {
            const ui::graph::TableWriter out(lua, lua_gettop(lua));
            out.number("frame", frameTime.get());
            out.number("step", stepTime.get());
            const auto systems = out.table("systems");
            for (std::size_t i = 0; i < slowest.size(); ++i) {
                const auto system = systems.item(static_cast<int>(i) + 1);
                system.text("name", slowest[i].first);
                system.number("seconds", slowest[i].second);
            }
            systems.resize(static_cast<int>(slowest.size()));
            // what systems report on themselves
            const auto& lines = world.getDebugStats().getLines();
            const auto reports = out.table("reports");
            for (std::size_t i = 0; i < lines.size(); ++i) {
                const auto report = reports.item(static_cast<int>(i) + 1);
                report.text("label", lines[i].label);
                report.text("value", lines[i].value);
            }
            reports.resize(static_cast<int>(lines.size()));
            // stored ones are alive too, but with nothing on them; they are counted apart
            out.integer("entities", static_cast<long long>(ecs.getAliveCount() - std::min(ecs.getAliveCount(), chunks.store().wholeEntityCount())));
            out.integer("enemies", static_cast<long long>(ecs.count<enemies::Enemy>()));
            out.integer("projectiles", static_cast<long long>(ecs.count<combat::Projectile>()));
            out.integer("quadtree_nodes", static_cast<long long>(world.getSpatialIndex().nodeCount()));
            out.integer("active_chunks", static_cast<long long>(chunks.count(engine::spatial::ChunkState::Active)));
            out.integer("loaded_chunks", static_cast<long long>(chunks.count(engine::spatial::ChunkState::Loaded)));
            out.integer("queued_chunks", static_cast<long long>(chunks.count(engine::spatial::ChunkState::Queued)));
            out.integer("saved_chunks", static_cast<long long>(chunks.store().chunkCount()));
            out.integer("stored_entities", static_cast<long long>(chunks.store().wholeEntityCount()));
            out.integer("stored_recipes", static_cast<long long>(chunks.store().recipeCount()));
            out.integer("stored_kb", static_cast<long long>((chunks.store().byteCount() + 1023) / 1024));
            out.integer("chunk_groups", static_cast<long long>(chunks.groupCount()));
            out.integer("sectors", static_cast<long long>(world.getSectors().sectorCount()));
            out.integer("structures", static_cast<long long>(world.getSectors().structureCount()));
            out.number("chunk_size", world.getSpatialIndex().grid().size());
            out.integer("errors", static_cast<long long>(engine::log::errorCount()));
            writeTags(out, world, window);
            writeMap(out, chunks);
        }
        lua_settop(lua, top);
    }
}
