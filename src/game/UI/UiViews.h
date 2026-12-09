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

namespace ms::inventory {
    class Spell;
    class Turret;
}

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

    // the always-on HUD: turrets (sprite, aim, mana), hull, abilities, wave and score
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

    // "Press E to pick up ..." over the item the ship is next to, and its card
    struct PickupPromptView {
        sf::Vector2f center; // the item, in window pixels
        std::string label;
        const inventory::Spell* spell = nullptr;
        const inventory::Turret* turret = nullptr;
        bool room = true; // a free slot or mount for it
    };

    struct ShopRow {
        std::string name;
        std::string kind;              // "Projectile", "Turret"...: its card's kind
        const sf::Sprite* icon = nullptr;
        int price = 0;
        std::string blocked;           // why it can't be bought ("SOLD", "NO SLOT"); empty if it can
    };

    struct ShopView {
        int wave = 0;
        int scrap = 0;
        std::span<const ShopRow> offers;
        int repairPrice = 0;
        int repairPercent = 0;
        std::string repairBlocked;
        int rerollPrice = 0;
        bool canReroll = true;
        std::string_view message;
    };

    struct ShopChoice {
        enum class Kind { Buy, Repair, Reroll, Close } kind;
        std::size_t offer = 0;
    };

    enum class RunMenuChoice { None, Resume, Restart, MainMenu };

    struct RunMenuView {
        bool gameOver = false;
        const scene_logic::RunStats& stats;
        int wave = 0;
        int bestScore = 0;
        bool newBestScore = false;
    };

    // ---- stats: the run report and a save file's record ----------------------------------

    // what stands for an enemy kind or a cause of death on the stats screens
    struct StatIcon {
        enum class Shape { Sprite, Rock, Hole, Unknown };
        Shape shape = Shape::Unknown;
        const sf::Sprite* sprite = nullptr; // Sprite: drawn as big as fits its box
        sf::Color tint = sf::Color::White;
    };

    // a number on a stats screen; it counts up from 0 when it first shows
    struct StatNumber {
        enum class Format { Plain, Time, Distance };
        std::string name; // "SCRAP RECOVERED"
        double value = 0.0;
        Format format = Format::Plain;
        std::string note; // "NEW BEST": after it, once it has counted up
    };

    // a kind of enemy (or what destroyed the ship) and how many times
    struct StatTally {
        std::string name;
        StatIcon icon;
        int count = 0; // the record shows a kind never killed (0) as unknown
    };

    // When the ship is lost: the run tallied line by line, a mark per kill, then what
    // destroyed it. Ui works out when each part shows from `seconds`; what showed between
    // `previous` and `seconds` comes back as marks, for the scene to tick to.
    struct RunReportView {
        float seconds = 0.f;  // since the report opened
        float previous = 0.f; // `seconds` the frame before
        bool showAll = false; // skipped: everything at once
        std::string pilotId; // its file number is made from it, as on the pilot screen
        std::string pilotName;
        const sf::Sprite* portrait = nullptr;
        std::span<const StatNumber> numbers;
        std::span<const StatTally> kills; // this run's, the most first
        StatTally lostTo;
    };

    struct RunReportResult {
        RunMenuChoice choice = RunMenuChoice::None;
        bool skip = false;    // clicked before it was all shown
        int marks = 0;        // lines and tally marks that showed this frame
        bool stamped = false; // LOST TO showed this frame
    };

    struct RecordPilotView {
        std::string name;
        const sf::Sprite* portrait = nullptr; // its portrait, or else its ship
        sf::Color tint = sf::Color::White;
        bool locked = false;
        int runs = 0;
        int deaths = 0;
        int bestWave = 0;
        float time = 0.f; // seconds flown
    };

    struct RecordRunView {
        std::string pilotName;
        int wave = 0;
        int score = 0;
        int kills = 0;
        float time = 0.f;
        std::string lostTo; // its name
        std::string endedAt;
    };

    // A save file's record: its numbers down the left with a mark for every ship lost,
    // the kills by kind, what destroyed the ships, the pilots and the last runs.
    struct RecordView {
        float seconds = 0.f; // since it opened, for the numbers counting up
        std::string name;    // the save file's
        std::string fileId;  // its file number is made from it
        std::string created; // "2026-12-07 15:40"
        std::span<const StatNumber> numbers;
        int deaths = 0;
        std::span<const StatTally> kills; // every enemy kind, never killed ones with 0
        int totalKills = 0;
        std::span<const StatTally> causes; // what destroyed the ships, the most first
        std::span<const RecordPilotView> pilots;
        std::span<const RecordRunView> runs; // the last runs, oldest first
    };

    enum class RecordChoice { None, Back };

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

    // ---- menus -------------------------------------------------------------------------

    enum class MainMenuChoice { None, Play, Settings, Exit };

    struct SaveFileRow {
        bool exists = false;
        std::string name;
        int runs = 0;           // filled run slots
        int bestScore = 0;
        std::string playTime;   // "1h 05m"
        bool confirming = false; // DELETE was pressed once
    };

    struct SaveFilesView {
        std::span<const SaveFileRow> rows;
        int slotCount = 0; // run slots per save file
    };

    struct SaveFilesChoice {
        enum class Kind { Open, New, Delete, ConfirmDelete, CancelDelete, Back } kind;
        int index = -1;
    };

    // a text box the scene keeps (Nuklear edits it in place)
    struct TextField {
        char* buffer = nullptr;
        int capacity = 0; // bytes, the terminating zero included
        int* length = nullptr;
    };

    struct RunSlotRow {
        bool filled = false;
        std::string pilot;
        std::string savedAt;
        int wave = 0;
        int score = 0;
        std::string time;
        bool confirming = false; // ABANDON was pressed once
    };

    struct RunSlotsView {
        TextField name;
        std::string summary; // best score, runs started...
        std::span<const RunSlotRow> slots;
    };

    struct RunSlotsChoice {
        enum class Kind { Rename, NewRun, Continue, Abandon, ConfirmAbandon, CancelAbandon, Collection, Record, Back } kind;
        int slot = -1;
    };

    // one of a pilot's stats against the standard: +40 for 1.4 times
    struct PilotStatView {
        std::string name; // "FIRE RATE"
        int percent = 0;
    };

    struct PilotAbilityView {
        std::string key;    // "LShift"; empty when it has none
        std::string name;
        std::string detail; // "12 s cooldown, lasts 4 s"
    };

    // a number of the pilot's ship as this pilot flies it
    struct ShipNumberView {
        std::string name;  // "HULL"
        std::string value; // "168"
    };

    struct PilotCardView {
        std::string id;
        std::string name;
        std::string description;
        const sf::Sprite* portrait = nullptr; // nullptr: it has none (its tile shows the ship)
        const sf::Sprite* ship = nullptr;
        sf::Color shipTint = sf::Color::White;
        std::string shipName;
        std::span<const ShipNumberView> shipNumbers;
        std::span<const PilotStatView> stats; // every stat, 0 included
        std::span<const PilotAbilityView> abilities;
        std::string kit;
        bool locked = false;
        std::string lockedHint;
    };

    // Before a run: the pilots in a list on the left, the selected one's portrait, ship,
    // record and stats on the right.
    struct PilotSelectView {
        std::span<const PilotCardView> cards;
        std::size_t selected = 0;
    };

    struct PilotSelectChoice {
        enum class Kind { Select, Start, Back } kind;
        std::size_t card = 0; // Select: the one clicked
    };

    struct CollectionEntryView {
        enum class State { Locked, Unlocked, Found };
        std::string name;
        std::string detail; // a pilot's description, or a locked one's hint
        State state = State::Locked;
        const sf::Sprite* icon = nullptr; // a spell's or turret's, or a pilot's ship
        sf::Color tint = sf::Color::White;
        const inventory::Spell* spell = nullptr;
        const inventory::Turret* turret = nullptr;
        const PilotCardView* pilot = nullptr; // an unlocked pilot's whole file: its row gets INFO
    };

    struct CollectionView {
        std::string title;
        std::array<std::string, 3> tabs; // "PILOTS 3/3"...
        int tab = 0;
        std::string summary;             // "25 of 25 unlocked, 3 found"
        std::span<const CollectionEntryView> entries;
        const PilotCardView* info = nullptr; // a pilot's file, open over the list
    };

    struct CollectionChoice {
        enum class Kind { Tab, Back, Info, CloseInfo } kind;
        int tab = 0;
        std::size_t entry = 0; // Info: the row whose INFO was pressed
    };

    struct SettingsView {
        std::span<const std::string> drawingOptions;
        int drawing = 0;
        std::span<const std::string> collisionOptions;
        int collision = 0;
        float volume = 1.f;
        std::string rendererNote; // "NOW: NVIDIA ... (RESTART TO SWITCH)"
    };

    struct SettingsChoice {
        std::optional<int> drawing;
        std::optional<int> collision;
        std::optional<float> volume;
        bool graphics = false;
        bool back = false;
    };

    struct GraphicsRow {
        std::string label;
        bool toggle = false; // a checkbox; else a slider
        bool on = false;
        float value = 0.f, min = 0.f, max = 1.f, step = 0.05f;
        int column = 0; // 0 effects, 1 lighting
    };

    struct GraphicsView {
        std::span<const GraphicsRow> rows;
    };

    struct GraphicsChoice {
        std::optional<std::size_t> row; // the row that changed, now `on` / `value`
        bool on = false;
        float value = 0.f;
        bool defaults = false;
        bool back = false;
    };
}

#endif //METEORSHIP_UIVIEWS_H
