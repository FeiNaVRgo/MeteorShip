#ifndef METEORSHIP_RUNVIEWS_H
#define METEORSHIP_RUNVIEWS_H

// The views over a run (UI_SCREENS.md): the HUD, which is always there, and those shown while
// they are wanted: the shop between waves, the loadout (TAB), pause, the run report, "Pick up
// ..." over the item in reach with its card, and F1's numbers. It reads the run and writes
// what each one shows into its model, every frame. What the player does in them comes back
// through Lua's `run` (lua_run_bindings.h).

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game/Run/CurrentRun.h"
#include "game/Scenes/RunReport.h"
#include "game/Screens/UiViews.h"
#include "ui/Graph/Stage.h"

namespace ms {
    class Game;
}

namespace ms::engine {
    class World;
}

namespace ms::content {
    class Catalog;
}

namespace ms::inventory {
    class Item;
}

namespace ms::run {
    class Shop;
    class WaveDirector;
}

namespace ms::screens {
    class DebugOverlay;
    class Ui;
}

namespace ms::scenes {
    class RunViews {
        using ViewId = ui::graph::Stage::ViewId; // 0 while it isn't shown

        Game& game;
        engine::World& world;
        const run::CurrentRun& run;
        const inventory::Inventory& inventory;
        const content::Catalog& catalog;
        const run::Shop& shop;
        const run::WaveDirector& waves;
        const screens::DebugOverlay& debugOverlay;

        ViewId hud = 0;
        ViewId minimapView = 0; // over the HUD and under everything else
        ViewId mapView = 0;     // M: the map screen, over everything else
        ViewId shopView = 0;
        ViewId pauseView = 0;
        ViewId reportView = 0;
        ViewId promptView = 0;
        ViewId loadoutView = 0; // TAB
        ViewId reactorView = 0; // over it, from its REACTOR button
        ViewId debugView = 0;   // F1
        RunReport report;       // once the ship is lost
        const inventory::Item* promptItem = nullptr; // the item whose card the prompt's model has
        std::vector<screens::AbilityReading> abilityReadings; // reused every frame

        [[nodiscard]] screens::HullReading hull() const;
        // shows the view while it is wanted and hides it once it isn't; true while it is shown
        static bool keepShown(screens::Ui& ui, ViewId& view, std::string_view name, bool wanted);
        // the HUD's model: the run's readings
        void writeHud(screens::Ui& ui, const screens::HullReading& hull, int bestScore);
        // the shop's model: its offers, what can be bought, repair, reroll, its last message
        void writeShop(screens::Ui& ui, const screens::HullReading& hull);
        // the loadout's model: every mount with its turret and spell slots, the backpack
        void writeLoadout(screens::Ui& ui);
        // the reactor board's: its sockets with their relics, where links and sockets go, the
        // shapes that are closed, what every origin's shapes do, what it costs
        void writeReactor(screens::Ui& ui);
        // the minimap's or the map screen's: the ship, the enemies, what is on the map by name.
        // (The ground and what lies there Lua draws through run.map.draw.)
        void writeMap(screens::Ui& ui, ViewId view);
        // "Press E to pick up ..." and the item's card, next to the item the ship can reach
        void drawPickupPrompt(screens::Ui& ui);

    public:
        // what it is given must outlive it
        RunViews(Game& game, engine::World& world, const run::CurrentRun& run, const inventory::Inventory& inventory,
                 const content::Catalog& catalog, const run::Shop& shop, const run::WaveDirector& waves,
                 const screens::DebugOverlay& debugOverlay)
            : game(game), world(world), run(run), inventory(inventory), catalog(catalog), shop(shop), waves(waves), debugOverlay(debugOverlay) {}

        // the run starts: its HUD
        void open();
        // the scene is left: all of them
        void close();
        // what the report shows; it opens with the run over
        void setReport(RunReport runReport) { report = std::move(runReport); }
        // shows, hides and fills them for this frame
        void draw(int bestScore);
    };
}

#endif //METEORSHIP_RUNVIEWS_H
