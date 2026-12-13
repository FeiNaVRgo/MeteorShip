#ifndef METEORSHIP_UIVIEWS_H
#define METEORSHIP_UIVIEWS_H

// What the scenes hand ui::Ui to show, and what it hands back when the player presses
// something. Plain data: the scenes gather it, Ui lays it out (Ui.h), so no scene draws.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Utility/DebugStats.h"
#include "game/Inventory/Inventory.h"
#include "game/SceneLogic/RunStats.h"

namespace ms::ui {
    // "m:ss"
    [[nodiscard]] std::string formatTime(float seconds);

    // ---- a run -------------------------------------------------------------------------

    // the ship's hull
    struct HullReading {
        float current = 0.f;
        float max = 0.f;
        bool dead = false;
        bool present = false; // false while there is no ship

        [[nodiscard]] float fraction() const { return max > 0.f ? current / max : 0.f; }
        // nothing to repair (also when there is no ship)
        [[nodiscard]] bool full() const { return !present || dead || current >= max; }
    };

    // one of the pilot's abilities
    struct AbilityReading {
        std::string name;
        std::string key;        // "LShift"; empty when it has none
        float readiness = 1.f;  // 1 when ready, 0 right after a use
        float remaining = 0.f;  // seconds until it is ready
        float active = 0.f;     // seconds it still runs (its duration); 0 when it isn't running
    };

    // what the always-on HUD shows: turrets (sprite, aim, mana), hull, abilities, wave and
    // score (Ui::hudData writes it into the table assets/screens/hud.xml reads)
    struct CombatHudView {
        HullReading hull;
        const scene_logic::RunStats& stats;
        const inventory::Inventory& inventory;
        std::span<const AbilityReading> abilities;
        std::span<const std::string> news; // "UNLOCKED spell: Arc Lance", newest last
        int wave = 0;                      // 0 before the first
        std::string waveNote;              // "next in 6s", "shop open"; empty while one is on
        int bestScore = 0;
        int scrap = 0;
        bool loadoutOpen = false; // the turret strip makes way for the loadout panel
    };

    // TAB: every slot, drag and drop, cards. While it is enabled Ui takes the mouse over
    // it (handle), so the game must not fire through it (capturesPointer).
    struct LoadoutView {
        inventory::Inventory& inventory;
        bool open = false;
        // false while the game is paused or over, or the console is open: no cards, and a
        // drag in progress goes back where it came from
        bool enabled = true;
        std::optional<sf::FloatRect> blocker; // a panel over it (the shop) that keeps its clicks
    };

    // an item dragged out of the loadout and let go away from it: throw it there
    struct ThrowRequest {
        inventory::SlotAddress source;
        sf::Vector2f releasedAt; // window pixels
    };

    // ---- F1 ----------------------------------------------------------------------------

    // one system's smoothed update time
    struct SystemTime {
        std::string_view name; // its class name without "System"
        float seconds = 0.f;
    };

    // smoothed timings in seconds, and counts
    struct DebugView {
        float frame = 0.f;
        float step = 0.f;
        std::vector<SystemTime> slowestSystems; // slowest first
        // what systems report on themselves (World::getDebugStats)
        std::span<const engine::utility::DebugStats::Line> reports;
        std::size_t entities = 0;
        std::size_t enemies = 0;
        std::size_t projectiles = 0;
        std::size_t quadtreeNodes = 0;
        std::size_t activeChunks = 0;
        std::size_t loadedChunks = 0;
        std::size_t queuedChunks = 0;
        std::size_t savedChunks = 0;    // unloaded, kept as they were left
        std::size_t storedEntities = 0; // put away whole in those (not in `entities`)
        std::size_t storedRecipes = 0;  // kept as recipes in those
        std::size_t storedBytes = 0;    // what they take at least
        std::size_t chunkGroups = 0;
        std::size_t sectors = 0;    // planned
        std::size_t structures = 0; // in those
        float chunkSize = 0.f;
        std::size_t errors = 0;
    };

    // a chunk's name tag, at the top-left corner of the part of it on screen
    struct ChunkLabel {
        sf::Vector2f position; // window pixels
        std::string text;
    };

    // what the chunk map shows for one chunk
    enum class ChunkCell : std::uint8_t {
        Unloaded, // nothing of it exists
        Saved,    // unloaded, kept as it was left for when it loads again
        Queued,   // should be loaded, waiting to be generated
        Loaded,   // generated and frozen
        Active,   // simulated
    };

    // the chunks around the view, as cells
    struct ChunkMapView {
        int columns = 0;
        int rows = 0;
        std::vector<ChunkCell> cells;    // row by row, top row first
        sf::IntRect view;                // the cells the view reaches into
        std::vector<sf::IntRect> groups; // chunk groups, as far as they are on the map
        std::optional<sf::Vector2i> origin; // the cell the run started in, when on the map
    };

}

#endif //METEORSHIP_UIVIEWS_H
