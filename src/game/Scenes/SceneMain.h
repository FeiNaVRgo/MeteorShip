#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

// A run: the ship, the waves, the shop between them, and game over.

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Event.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Input/InputStack.h"
#include "engine/Saves/Parts.h"
#include "game/Combat/CombatEvents.h"
#include "engine/Events/Event.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Core/Timing.h"
#include "game/Run/Simulation.h"
#include "game/Drawing/Starfield.h"
#include "game/Inventory/Inventory.h"
#include "game/Content/Catalog.h"
#include "game/Content/EntityFactory.h"
#include "game/Run/RunStats.h"
#include "game/Saves/SaveData.h"
#include "game/Saves/Stats.h"
#include "game/Scenes/SceneBase.h"
#include "game/Scenes/StatIcons.h"
#include "game/World/Spawners.h"
#include "game/Run/Shop.h"
#include "game/Run/WaveSpawner.h"
#include "game/Screens/DebugOverlay.h"
#include "ui/Graph/Stage.h"
#include "game/Screens/UiViews.h"

namespace ms::combat {
    struct Health;
}

namespace ms::inventory {
    struct Pickup;
    struct PickupReach;
}

namespace ms::scenes {
    class SceneMain : public SceneBase {
        enum class State { Playing, Paused, GameOver };

        inventory::Inventory inventory;
        const content::Catalog& catalog; // the game's
        content::EntityFactory factory;
        // how the world makes enemies, scrap, bodies and items, by recipe, and rolls loot;
        // provided to the world (installMakers), which only the scene's systems and scripts step
        engine::spatial::EntityMakers makers;
        world::LootSpawner lootSpawner;
        // the inventory with nothing in it, put back at the start of every run before the
        // pilot's kit goes in, so purchases and pickups don't carry over into the next one
        inventory::Inventory::Loadout emptyLoadout;
        // who flies this run (pilots.define); empty when there are no pilots at all
        std::string pilotId;

        // the run; init() starts all of it over
        engine::core::FixedTimestep<run::SimulationStep> simulation;
        State state = State::Playing;
        engine::ecs::Entity player = engine::ecs::NullEntity; // the ship, while there is one
        run::RunStats stats;
        int bestScore = 0; // the save file's, or this session's for a run that isn't saved
        bool newBestScore = false;
        // where this run is saved (RunSetup when it started); -1 when it isn't
        int runProfile = -1;
        int runSlot = -1;
        std::uint64_t runSeed = 0;
        int savedWave = 0;          // the last wave the run was saved after
        float timeCounted = 0.f;    // of stats.timeSurvived, what is in the save file's play time
        run::WaveSpawner waves;
        int scrap = 0; // dropped by enemies, spent in the shop
        // what loot may drop and the shop may offer: what the save file has unlocked
        inventory::ItemFilter itemAvailable;
        // "Unlocked: ..." news on screen, newest last
        struct Toast {
            std::string text;
            float timeLeft = 0.f;
        };
        std::vector<Toast> toasts;
        float scrapFraction = 0.f; // what the pilot's scrap_gain added beyond whole pieces, so far

        // ---- stats (saves/Stats.h) ----
        saves::Counters runCounters; // this run's; the save file's go up at the same time
        // what has been dealt, taken and flown but not counted yet (counters are whole numbers)
        float damageDealt = 0.f;
        float damageTaken = 0.f;
        float distanceFlown = 0.f;
        std::optional<sf::Vector2f> lastShipPosition;
        std::string lastHitBy; // what last damaged the ship, as a cause (Stats.h)
        std::string lostTo;    // what destroyed it
        // enemies destroyed lately and what they were, for the shots still flying from them
        std::deque<std::pair<engine::ecs::Entity, std::string>> fallen;
        // the run report, once the ship is lost (the view run_report.xml; its controller
        // plays it out)
        StatIcons icons;
        std::vector<StatNumber> reportNumbers;
        std::vector<StatTally> reportKills;
        StatTally reportLostTo;
        std::string reportPortrait; // the pilot's picture, a sprite's name
        std::string reportPilot;    // the pilot's name
        // the Steam overlay was open last frame (it pauses the run when it opens)
        bool overlayWasOpen = false;

        // the shop between waves: it opens when a wave is cleared and holds the
        // next wave back until it is closed
        run::Shop shop;
        bool shopOpen = false;
        int shopWave = 0;        // the wave whose shop was last opened
        std::string shopMessage; // the last thing the shop said ("Bought ...")

        engine::saves::Parts runParts; // listRunParts

        // The run's own keys, under the views and the scripts' layers (LayerPlace::World):
        // Escape pauses and resumes, F1-F3 the debug views, and the loadout and interact
        // controls. It takes what it acts on; the rest goes on to the game's listeners, and
        // what is held goes to the world (Controls.h: isHeld).
        class Keys final : public engine::input::InputLayer {
            SceneMain& scene;

        public:
            explicit Keys(SceneMain& owner) : scene(owner) {}
            engine::input::Handled handle(const sf::Event& event) override;
        };
        Keys keys{*this};

        // what the views asked for through Lua's `run` (installRunApi), carried out at the
        // start of the next update, so the scene is never torn down while a view's Lua runs
        enum class MenuAction { None, Resume, Restart, MainMenu };
        struct ShopAction {
            enum class Kind { Buy, Repair, Reroll, Close } kind;
            std::size_t offer = 0;
        };
        MenuAction pendingAction = MenuAction::None;
        std::optional<ShopAction> pendingShopAction;
        // items dragged out of the loadout, to throw into space
        struct Throw {
            inventory::SlotAddress source;
            sf::Vector2f releasedAt; // window pixels
        };
        std::vector<Throw> pendingThrows;
        // TAB: every slot, drag and drop (the game keeps running)
        bool loadoutOpen = false;

        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::scoped_connection> connections;
        drawing::Starfield starfield;
        screens::DebugOverlay debugOverlay;
        // the HUD over the world: the view assets/screens/hud.xml (controller
        // scripts/lua/ui/hud.lua), its model fed the run's readings every frame (drawUI)
        ui::graph::Stage::ViewId hud = 0;
        // the views over the run while they are wanted (drawUI): the shop between waves,
        // pause, the run report, and "Pick up ..." over the item in reach with its card
        ui::graph::Stage::ViewId shopView = 0;
        ui::graph::Stage::ViewId pauseView = 0;
        ui::graph::Stage::ViewId reportView = 0;
        ui::graph::Stage::ViewId promptView = 0;
        ui::graph::Stage::ViewId loadoutView = 0; // TAB
        ui::graph::Stage::ViewId debugView = 0;   // F1
        // the spells' kinds for the loadout's slots ("projectile"...), worked out once per
        // inventory version
        std::uint64_t kindsVersion = ~std::uint64_t{0};
        std::unordered_map<const inventory::Spell*, std::string> spellKinds;
        const inventory::Item* promptItem = nullptr; // the item whose card the prompt's model has
        // F3: save the next frame's render buffers as PNGs
        bool captureRequested = false;
        // reused every frame by drawEnemyIndicators and drawUI
        std::vector<sf::Vector2f> indicatorPositions;
        std::vector<screens::AbilityReading> abilityReadings;

        // the world's systems, in the order they run; the world keeps them
        void registerSystems();
        // registers how each kind of thing is made and provides it to the world: Lua's
        // world:spawn_enemy, spawn_body, spawn_scrap and spawn_loot, chunk generators,
        // structures, and what a chunk or a saved run makes again
        void installMakers();
        void subscribe();
        // calls handler for every event of type E until destroy()
        template<typename E, typename Handler>
        void listen(Handler&& handler);

        // the ship's health, position and pickup reach; nullptr / nullopt while there is no ship
        [[nodiscard]] combat::Health* playerHealth() const;
        [[nodiscard]] std::optional<sf::Vector2f> playerPosition() const;
        [[nodiscard]] inventory::PickupReach* playerReach() const;
        [[nodiscard]] screens::HullReading playerHull() const;

        // the pilot the menus chose (RunSetup), else the first one; its id, empty without any
        [[nodiscard]] std::string choosePilot() const;
        // the pilot's kit (or the "starting" items) into the emptied inventory
        void equipPilot();
        // the pilot's ship, with the pilot's stats and parts on it; runStarts: a new run,
        // so the pilot's on_start runs (not for a saved run carried on)
        void createPlayer(bool runStarts);

        // ---- saving (saves::Profiles) ----
        // the save file this run is kept in; nullptr for a run that isn't saved
        [[nodiscard]] saves::ProfileData* profile() const;
        // The run's state that isn't an entity, saved under these names as it is
        // (RunSave::parts). Listed once, by the constructor: to save something new about
        // the run, keep it in a plain struct (or number, map...) and add a line there.
        void listRunParts();
        // everything about the run, the whole world included, as a run file holds it
        [[nodiscard]] saves::RunSave captureRun();
        // writes the run into its slot (with the play time so far); nothing for a run that isn't saved
        void saveRun();
        // carries on with a saved run in the freshly cleared world: what init() hasn't
        // already set up from it (the chunks, the ship's saved components, the parts)
        void restoreRun(const saves::RunSave& run);
        // adds the play time since the last call to the save file (not written yet)
        void countPlayTime();
        // the ship was lost: the save file's records, and the slot's run is gone
        void recordRunLost();

        // ---- stats (saves/Stats.h) ----
        // adds to this run's counter and the save file's
        void count(std::string_view key, int amount = 1);
        // what an entity is, as a cause of death: an enemy's id, a body's kind, "self", "unknown"
        [[nodiscard]] std::string causeOf(engine::ecs::Entity source) const;
        // damage dealt by the ship, and taken by it (and by what)
        void onEntityDamaged(const combat::EntityDamaged& event);
        // how far the ship moved since the last step
        void countDistance();
        // the run report's numbers, kills and cause, from this run's counters
        void buildReport();

        // ---- unlocks (saves/Unlocks.h, unlocks.rule) ----
        // whether loot and the shop may give it: open from the start, or unlocked
        [[nodiscard]] bool isAvailable(inventory::ItemKind kind, std::string_view id) const;
        // runs the unlock rules for this run's save file; what they unlock is announced
        void checkUnlocks();
        // the save file's news as toasts, with the "unlock" action
        void announceUnlocks();
        // notes in the save file that the player had it (the collection shows it as found)
        void markFound(std::string_view kind, std::string_view id);
        void markFound(const inventory::Spell& spell);
        void markFound(const inventory::Turret& turret);
        void markFound(const inventory::Item& item);
        // where a roll of loot happens: the wave, how far out `position` is, and whether it
        // was dropped by something in space (a chunk's) rather than by a wave
        [[nodiscard]] run::LootContext lootContext(sf::Vector2f position, bool inSpace) const;
        // the shop's offers: the "shop" loot table at the wave's tier, different items
        [[nodiscard]] std::vector<inventory::ItemRef> pickShopOffers(std::size_t count) const;
        // the pilot's on_kill / on_wave_started (ship::PilotHooks), if it has one
        void runPilotHook(engine::ecs::Entity victim, int wave, bool kill);
        // moves the world camera towards the ship; snap jumps straight there
        void updateCamera(float elapsedTime, bool snap);
        // one fixed simulation step: systems, the events they raised, then the waves
        void step(float deltaTime);
        // an enemy's score and loot, a body kind's on_death, and the "death" action
        void onEntityDied(const combat::EntityDied& event);
        // the pickup system hands over what the ship touched (or E picked up); true = taken
        bool collectPickup(const inventory::Pickup& pickup);
        // the inventory panel's throw: the item leaves the ship towards where the mouse let go
        void throwItem(const inventory::SlotAddress& source, sf::Vector2f releasedAt);
        void enterGameOver();
        void setPaused(bool paused);
        // a key or mouse button went down: the loadout and interact controls (Controls.h);
        // true when it is one of them (taken, even when it does nothing now)
        bool controlPressed(const sf::Event& event);

        void openShop();
        // puts a bought item into the inventory; false when there's no room for it
        bool deliver(const run::ShopItem& item);
        void runShopAction();
        void runPendingAction();
        // Lua's `run` for the views' controllers while this scene runs: run.buy(offer),
        // run.repair(), run.reroll(), run.next_wave(), run.resume(), run.restart(),
        // run.main_menu() and run.throw(slot, x, y) are carried out at the start of the next
        // update; run.move(from, to), run.can_move(from, to), run.toggle_aim(mount) and
        // run.card(slot) at once (UI_SCREENS.md)
        void installRunApi();
        void removeRunApi();

        void drawWorld(float elapsedTime);
        // arrows on the window edge pointing at enemies outside the view
        void drawEnemyIndicators();
        // shows the view while it is wanted and hides it once it isn't; true while it is shown
        static bool keepShown(screens::Ui& ui, ui::graph::Stage::ViewId& view, std::string_view name, bool wanted);
        // "Press E to pick up ..." and the item's card, next to the item the ship can reach
        void drawPickupPrompt(screens::Ui& ui);
        // the shop's model: its offers, what can be bought, repair, reroll, its last message
        void writeShop(screens::Ui& ui, const screens::HullReading& hull);
        // the run report's model: whose run, its numbers, kills and what destroyed the ship
        void writeReport();
        // the loadout's model: every mount with its turret and spell slots, the backpack
        void writeLoadout(screens::Ui& ui);
        // hands every queued world event to its listeners (removals, hits, deaths)
        void dispatchWorldEvents();

    public:
        SceneMain(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI() override;
    };
}

#endif //METEORSHIP_SCENEMAIN_H
