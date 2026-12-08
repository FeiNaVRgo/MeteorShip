#include "game/UI/Ui.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

// F1: numbers for chasing performance problems, a tag on every chunk on screen and the
// chunk map. In the monospaced font, so the columns line up.

namespace ms::ui {
    using namespace draw;

    namespace {
        nk_color chunkColor(const ChunkCell cell) {
            switch (cell) {
                case ChunkCell::Active: return {70, 210, 255, 255};
                case ChunkCell::Loaded: return {240, 180, 60, 255};
                case ChunkCell::Queued: return {190, 110, 255, 255};
                case ChunkCell::Saved: return {70, 125, 95, 255};
                case ChunkCell::Unloaded: break;
            }
            return {45, 50, 62, 255};
        }
    }

    void Ui::debugOverlay(const DebugView& view, const std::span<const ChunkLabel> labels, const ChunkMapView& map) {
        const auto& mono = fonts.mono;
        const float lineHeight = 14.f;

        // ---- the chunk tags, behind everything ----
        if (beginLayer("ChunkLabels", true)) {
            auto* paint = canvas();
            for (const auto& [position, tag] : labels) {
                const auto box = nk_rect(std::round(position.x), std::round(position.y), std::round(mono.width(tag) + 8.f), lineHeight + 2.f);
                rect(paint, box, {0, 0, 0, 150});
                textIn(paint, mono, box, tag, Cyan, Align::Center);
            }
        }
        nk_end(ctx);

        // ---- the numbers, under the turret strip ----
        std::vector<std::string> lines{
            std::format("Frame  {:.2f} ms ({:.0f} fps)", view.frame * 1000.f, view.frame > 0.f ? 1.f / view.frame : 0.f),
            std::format("Step   {:.2f} ms", view.step * 1000.f),
        };
        for (const auto& [name, seconds] : view.slowestSystems) lines.push_back(std::format("  {:<13}{:.2f} ms", name, seconds * 1000.f));
        for (const auto& [label, value] : view.reports) lines.push_back(std::format("{:<12}{}", label, value));
        lines.insert(lines.end(), {
            std::format("Entities    {}", view.entities),
            std::format("Enemies     {}", view.enemies),
            std::format("Projectiles {}", view.projectiles),
            std::format("Chunks      {} active, {} loaded", view.activeChunks, view.loadedChunks),
            std::format("            {} queued, {} saved", view.queuedChunks, view.savedChunks),
            std::format("Stored      {} whole, {} recipes", view.storedEntities, view.storedRecipes),
            std::format("            {} KB+", (view.storedBytes + 1023) / 1024),
            std::format("Chunk size  {:.0f} px, {} groups", view.chunkSize, view.chunkGroups),
            std::format("Sectors     {}, {} structures", view.sectors, view.structures),
            std::format("Quadtrees   {} nodes", view.quadtreeNodes),
            std::format("Errors      {}", view.errors),
        });
        float width = 0.f;
        for (const auto& line : lines) width = std::max(width, mono.width(line));
        const auto numbers = nk_rect(16.f, 170.f, std::round(width + 24.f), static_cast<float>(lines.size()) * lineHeight + 20.f);
        if (beginLayer("DebugNumbers", true)) {
            auto* paint = canvas();
            frame(paint, numbers, PanelBorder, {3, 8, 12, 220}, 2.f);
            for (std::size_t i = 0; i < lines.size(); ++i) {
                text(paint, mono, numbers.x + 12.f, numbers.y + 10.f + static_cast<float>(i) * lineHeight + mono.cap + 2.f, lines[i],
                     i < 2 ? Cyan : TextDim);
            }
        }
        nk_end(ctx);

        // ---- the chunk map, in the bottom right ----
        if (map.columns <= 0 || map.rows <= 0) return;
        constexpr float Cell = 9.f;
        constexpr float Pitch = 10.f; // a cell and the gap after it
        const sf::Vector2f mapSize{static_cast<float>(map.columns) * Pitch, static_cast<float>(map.rows) * Pitch};
        const float boxWidth = std::max(mapSize.x, 310.f) + 24.f;
        const float boxHeight = mapSize.y + 2.f * lineHeight + 36.f;
        const auto size = windowSize();
        const auto box = nk_rect(std::round(size.x - boxWidth - 16.f), std::round(size.y - boxHeight - 32.f), boxWidth, boxHeight);
        if (beginLayer("ChunkMap", true)) {
            auto* paint = canvas();
            frame(paint, box, PanelBorder, {3, 8, 12, 220}, 2.f);
            text(paint, mono, box.x + 12.f, box.y + 10.f + mono.cap + 2.f, "Chunks (F1)", Cyan);
            const float left = std::round(box.x + (box.w - mapSize.x) / 2.f);
            const float top = box.y + 12.f + lineHeight + 6.f;
            const auto cellRect = [&](const int column, const int row, const float in) {
                return nk_rect(left + static_cast<float>(column) * Pitch + in, top + static_cast<float>(row) * Pitch + in, Cell - 2.f * in,
                               Cell - 2.f * in);
            };
            for (int row = 0; row < map.rows; ++row) {
                for (int column = 0; column < map.columns; ++column) {
                    rect(paint, cellRect(column, row, 0.f), chunkColor(map.cells[static_cast<std::size_t>(row * map.columns + column)]));
                }
            }
            // the view, and where the run started
            outline(paint,
                    nk_rect(left + static_cast<float>(map.view.position.x) * Pitch - 2.f, top + static_cast<float>(map.view.position.y) * Pitch - 2.f,
                            static_cast<float>(map.view.size.x) * Pitch + 3.f, static_cast<float>(map.view.size.y) * Pitch + 3.f),
                    White, 1.f);
            if (map.origin) rect(paint, cellRect(map.origin->x, map.origin->y, 3.f), White);
            // chunk groups, outlined
            for (const auto& group : map.groups) {
                outline(paint,
                        nk_rect(left + static_cast<float>(group.position.x) * Pitch - 1.f, top + static_cast<float>(group.position.y) * Pitch - 1.f,
                                static_cast<float>(group.size.x) * Pitch + 1.f, static_cast<float>(group.size.y) * Pitch + 1.f),
                        Warn, 1.f);
            }
            // what the colours mean
            float x = box.x + 12.f;
            const float legend = top + mapSize.y + 8.f;
            for (const auto& [cell, name] : {std::pair{ChunkCell::Active, "active"}, std::pair{ChunkCell::Loaded, "loaded"},
                                             std::pair{ChunkCell::Queued, "queued"}, std::pair{ChunkCell::Saved, "saved"}}) {
                rect(paint, nk_rect(x, legend + 2.f, Cell, Cell), chunkColor(cell));
                x += Cell + 4.f;
                text(paint, mono, x, legend + mono.cap + 2.f, name, TextDim);
                x += mono.width(name) + 10.f;
            }
            outline(paint, nk_rect(x, legend + 2.f, Cell, Cell), Warn, 1.f);
            text(paint, mono, x + Cell + 4.f, legend + mono.cap + 2.f, "group", TextDim);
        }
        nk_end(ctx);
    }
}
