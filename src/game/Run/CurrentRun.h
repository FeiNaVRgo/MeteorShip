#ifndef METEORSHIP_CURRENTRUN_H
#define METEORSHIP_CURRENTRUN_H

// One run, from its first moment until its ship is lost or it is left: who flies it, where it
// is saved, what it has earned and counted, and what is on screen. The main scene keeps one
// next to what plays the run (the world, the inventory, the waves and the shop).
//
// A new run is a fresh one (SceneMain::init: `run = {}`), so whatever is added here starts
// over by itself. What a saved run keeps of it is listed in RunSaver::listParts.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "game/Inventory/Inventory.h"
#include "game/Run/Reactor.h"
#include "game/Run/RunCounts.h"
#include "game/Run/RunStats.h"
#include "game/Run/StarMap.h"

namespace ms::run {
    enum class MenuAction { None, Resume, Restart, MainMenu };

    struct ShopAction {
        enum class Kind { Buy, Repair, Reroll, Link, Socket, Close } kind; // Link, Socket: for the reactor
        std::size_t offer = 0; // Buy: which, from 0
    };

    // an item dragged out of the loadout, to throw into space
    struct ThrownItem {
        inventory::SlotAddress source;
        sf::Vector2f releasedAt; // window pixels
    };

    // What the views asked for through Lua's `run` (game/Scenes/lua_run_bindings.h). The scene
    // carries it out at the start of its next update, so it is never torn down while a view's
    // Lua runs.
    struct RunRequests {
        MenuAction menu = MenuAction::None;
        std::optional<ShopAction> shop;
        std::vector<ThrownItem> thrown;
    };

    // "UNLOCKED ..." news on screen
    struct Toast {
        std::string text;
        float timeLeft = 0.f;
    };

    struct CurrentRun {
        enum class State { Playing, Paused, GameOver };
        State state = State::Playing;

        std::string pilotId; // who flies it (pilots.define); empty when there are no pilots at all
        engine::ecs::Entity player = engine::ecs::NullEntity; // the ship, while there is one
        std::uint64_t seed = 0;

        // ---- where it is saved (RunSetup when it started); -1 when it isn't ----
        int profile = -1;
        int slot = -1;
        int savedWave = 0;       // the last wave it was saved after
        float timeCounted = 0.f; // of stats.timeSurvived, what is in the save file's play time

        // ---- what it has earned ----
        RunStats stats;
        bool newBestScore = false; // known once the ship is lost
        RunCounts counts;
        int scrap = 0;             // dropped by enemies, spent in the shop
        WholePieces scrapFraction; // what the pilot's scrap_gain adds beyond whole pieces
        Reactor reactor;           // its relics on the board, and how they are linked
        std::uint64_t reactorChanges = 0; // goes up with every change to it, for what follows from it

        // ---- where it has been: the minimap and the map screen (Run/StarMap.h) ----
        StarMap map;
        float surveyIn = 0.f; // seconds until the ship looks around for it again

        // ---- the shop between waves: it opens when a wave is cleared and holds the next
        //      wave back until it is closed ----
        bool shopOpen = false;
        int shopWave = 0;        // the wave whose shop was last opened
        std::string shopMessage; // the last thing the shop said ("Bought ...")

        // ---- on screen ----
        bool loadoutOpen = false;      // TAB: every slot, drag and drop (the game keeps running)
        bool reactorOpen = false;      // the reactor board over it, from its REACTOR button
        bool mapOpen = false;          // the map screen, over everything else of the run
        bool overlayWasOpen = false;   // the Steam overlay, last frame (it pauses the run when it opens)
        std::vector<Toast> toasts;     // newest last
        RunRequests requests;

        [[nodiscard]] bool playing() const { return state == State::Playing; }
        [[nodiscard]] bool over() const { return state == State::GameOver; }
    };
}

#endif //METEORSHIP_CURRENTRUN_H
