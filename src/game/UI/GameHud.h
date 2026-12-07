#ifndef METEORSHIP_GAMEHUD_H
#define METEORSHIP_GAMEHUD_H

// Everything SceneMain shows on top of the game: the status bar, the F1 debug numbers,
// the pause / game over menu and the shop. The scene hands over a snapshot of what to
// show and gets back what the player pressed; how it is laid out stays in here.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>

#include "game/SceneLogic/RunStats.h"
#include "game/SceneLogic/Shop.h"
#include "game/SceneLogic/Waves.h"
#include "engine/Utility/DebugStats.h"
#include "engine/nuklear_config.h"

namespace ms::ui {
    // "m:ss"
    [[nodiscard]] std::string formatTime(float seconds);

    // the ship's hull, as the panels need it
    struct HullReading {
        float current = 0.f;
        float max = 0.f;
        bool dead = false;
        bool present = false; // false while there is no ship

        [[nodiscard]] float fraction() const { return max > 0.f ? current / max : 0.f; }
        // nothing to repair (also when there is no ship)
        [[nodiscard]] bool full() const { return !present || dead || current >= max; }
    };

    struct StatusView {
        HullReading hull;
        const scene_logic::RunStats& stats;
        const scene_logic::WaveDirector& waves;
        int bestScore = 0;
        int scrap = 0;
        bool shopOpen = false;
    };

    // one of the pilot's abilities, as its row above the status bar shows it
    struct AbilityReading {
        std::string name;
        std::string key;        // "LShift"; empty when it has none
        float readiness = 1.f;  // 1 when ready, 0 right after a use
        float remaining = 0.f;  // seconds until it is ready
        float active = 0.f;     // seconds it still runs (its duration); 0 when it isn't running
    };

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

    // F1: a chunk's name tag, at the top-left corner of the part of it on screen
    struct ChunkLabel {
        sf::Vector2f position; // window pixels
        std::string text;
    };

    // F1: what the chunk map panel shows for one chunk
    enum class ChunkCell : std::uint8_t {
        Unloaded, // nothing of it exists
        Saved,    // unloaded, kept as it was left for when it loads again
        Queued,   // should be loaded, waiting to be generated
        Loaded,   // generated and frozen
        Active,   // simulated
    };

    // F1: the chunks around the view, as cells
    struct ChunkMapView {
        int columns = 0;
        int rows = 0;
        std::vector<ChunkCell> cells; // row by row, top row first
        sf::IntRect view;             // the cells the view reaches into
        std::vector<sf::IntRect> groups; // chunk groups, as far as they are on the map
        std::optional<sf::Vector2i> origin; // the cell the run started in, when on the map
    };

    enum class RunMenuChoice { None, Resume, Restart, MainMenu };

    struct RunMenuView {
        bool gameOver = false;
        const scene_logic::RunStats& stats;
        int wave = 0;
        int bestScore = 0;
        bool newBestScore = false;
    };

    struct ShopChoice {
        enum class Kind { Buy, Repair, Reroll, Close } kind;
        std::size_t offer = 0;
    };

    struct ShopView {
        const scene_logic::Shop& shop;
        int wave = 0;
        int scrap = 0;
        HullReading hull;
        bool spellRoom = false;
        bool mountRoom = false;
        std::string_view message;
    };

    class GameHud {
        nk_style_button buttonSkin;

    public:
        explicit GameHud(const nk_style_button& buttonSkin) : buttonSkin(buttonSkin) {}

        // hull, score and wave, bottom centre
        void drawStatus(nk_context* ctx, sf::Vector2u window, const StatusView& view) const;
        // the pilot's abilities and their cooldowns, just above the status bar
        void drawAbilities(nk_context* ctx, sf::Vector2u window, std::span<const AbilityReading> abilities) const;
        // news for the player ("UNLOCKED spell: Arc Lance"), top centre, one line each
        void drawNews(nk_context* ctx, sf::Vector2u window, std::span<const std::string> lines) const;
        // F1: numbers for chasing performance problems
        void drawDebug(nk_context* ctx, sf::Vector2u window, const DebugView& view) const;
        // F1: the chunk tags, behind every other window
        void drawChunkLabels(nk_context* ctx, sf::Vector2u window, std::span<const ChunkLabel> labels) const;
        // F1: which chunks are active, loaded, queued and unloaded, top right
        void drawChunkMap(nk_context* ctx, sf::Vector2u window, const ChunkMapView& view) const;
        // pause or game over; returns the button pressed this frame
        RunMenuChoice drawRunMenu(nk_context* ctx, sf::Vector2u window, const RunMenuView& view) const;

        // where the shop goes, so clicks there can be kept from the inventory
        [[nodiscard]] static sf::FloatRect shopBounds(sf::Vector2u window);
        // returns the button pressed this frame
        std::optional<ShopChoice> drawShop(nk_context* ctx, sf::Vector2u window, const ShopView& view) const;
    };
}

#endif //METEORSHIP_GAMEHUD_H
