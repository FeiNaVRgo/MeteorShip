#include "game/UI/DebugOverlay.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/RenderWindow.hpp>

#include "engine/ECS/World.h"
#include "engine/Utility/Log.h"
#include "game/Components/Enemy.h"
#include "game/Components/Projectile.h"
#include "game/UI/GameHud.h"

namespace ms::ui {
    namespace {
        // how many of the slowest systems the overlay lists
        constexpr std::size_t SlowestShown = 5;

        // "BehaviorSystem" -> "Behavior"
        std::string_view shortName(std::string_view name) {
            if (name.ends_with("System") && name.size() > 6) name.remove_suffix(6);
            return name;
        }

        // a tag for each chunk on screen: its coordinates, state, generator and counts
        std::vector<ChunkLabel> chunkLabels(engine::World& world, const sf::RenderWindow& window) {
            std::vector<ChunkLabel> labels;
            const auto& index = world.getSpatialIndex();
            const auto& chunks = world.getChunks();
            const auto& camera = world.getCamera();
            const auto visible = engine::utility::visibleArea(camera);
            index.forEachChunk([&](const engine::systems::ChunkCoord coord, const engine::systems::Quadtree& tree) {
                const auto shown = index.grid().boundsOf(coord).findIntersection(visible);
                if (!shown) return;
                const auto corner = sf::Vector2f(window.mapCoordsToPixel(shown->position, camera));
                std::string text = std::format("({}, {})", coord.x, coord.y);
                if (const auto* chunk = chunks.find(coord)) {
                    text += std::format(" {} {}", engine::systems::nameOf(chunk->state),
                                        chunk->generator.empty() ? std::string("(none)") : chunk->generator);
                    if (const auto kept = chunks.memberCount(world.getECS(), coord, *chunk)) {
                        text += std::format(", keeps {}", kept);
                    }
                    if (world.getSectors().structureAt(coord)) {
                        text += ", structure";
                    } else if (chunks.groupOf(coord)) {
                        text += ", grouped";
                    }
                }
                text += std::format(", {} indexed", tree.queryAll().size());
                labels.push_back({.position = corner + sf::Vector2f(4.f, 4.f), .text = std::move(text)});
            });
            return labels;
        }

        ChunkCell cellOf(const engine::systems::ChunkMap& chunks, const engine::systems::ChunkCoord coord) {
            if (const auto state = chunks.stateOf(coord)) {
                switch (*state) {
                    case engine::systems::ChunkState::Active: return ChunkCell::Active;
                    case engine::systems::ChunkState::Loaded: return ChunkCell::Loaded;
                    case engine::systems::ChunkState::Queued: return ChunkCell::Queued;
                }
            }
            return chunks.isSaved(coord) ? ChunkCell::Saved : ChunkCell::Unloaded;
        }

        // every chunk around the view and its state
        ChunkMapView chunkMapView(const engine::systems::ChunkMap& chunks) {
            // the unload ring and one more, so the unloaded edge shows
            const auto range = chunks.keepRange().grown(1);
            if (range.empty()) return {};
            // a part of the map as cells, counted from its top-left corner
            const auto cellsOf = [&range](const engine::systems::ChunkRange& part) {
                return sf::IntRect{{part.min.x - range.min.x, part.min.y - range.min.y}, {part.width(), part.height()}};
            };
            ChunkMapView view{.columns = range.width(), .rows = range.height()};
            view.cells.reserve(range.count());
            range.forEach([&](const engine::systems::ChunkCoord coord) { view.cells.push_back(cellOf(chunks, coord)); });
            view.view = cellsOf(chunks.viewRange());
            chunks.forEachGroup([&](const engine::systems::ChunkRange& group) {
                if (const auto shown = group.overlap(range); !shown.empty()) view.groups.push_back(cellsOf(shown));
            });
            if (const auto origin = chunks.getOrigin(); range.contains(origin)) {
                view.origin = sf::Vector2i{origin.x - range.min.x, origin.y - range.min.y};
            }
            return view;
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

    void DebugOverlay::draw(nk_context* ctx, const GameHud& hud, engine::World& world, const sf::RenderWindow& window) const {
        const auto size = window.getSize();
        auto& ecs = world.getECS();
        const auto& chunks = world.getChunks();
        std::vector<SystemTime> slowest;
        for (std::size_t i = 0; i < systemTimes.size(); ++i) slowest.push_back({systemNames[i], systemTimes[i].get()});
        std::ranges::sort(slowest, std::ranges::greater{}, &SystemTime::seconds);
        if (slowest.size() > SlowestShown) slowest.resize(SlowestShown);

        hud.drawChunkLabels(ctx, size, chunkLabels(world, window));
        hud.drawDebug(ctx, size, {
            .frame = frameTime.get(),
            .step = stepTime.get(),
            .slowestSystems = std::move(slowest),
            .reports = world.getDebugStats().getLines(),
            // stored ones are alive too, but with nothing on them; they are counted apart
            .entities = ecs.getAliveCount() - std::min(ecs.getAliveCount(), chunks.storedEntityCount()),
            .enemies = ecs.count<components::Enemy>(),
            .projectiles = ecs.count<components::Projectile>(),
            .quadtreeNodes = world.getSpatialIndex().nodeCount(),
            .activeChunks = chunks.count(engine::systems::ChunkState::Active),
            .loadedChunks = chunks.count(engine::systems::ChunkState::Loaded),
            .queuedChunks = chunks.count(engine::systems::ChunkState::Queued),
            .savedChunks = chunks.savedCount(),
            .storedEntities = chunks.storedEntityCount(),
            .storedRecipes = chunks.recipeCount(),
            .storedBytes = chunks.storedByteCount(),
            .chunkGroups = chunks.groupCount(),
            .sectors = world.getSectors().sectorCount(),
            .structures = world.getSectors().structureCount(),
            .chunkSize = world.getSpatialIndex().grid().size(),
            .errors = engine::logging::errorCount(),
        });
        hud.drawChunkMap(ctx, size, chunkMapView(chunks));
    }
}
