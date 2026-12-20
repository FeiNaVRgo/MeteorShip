#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

// A run: the ship, the waves, the shop between them, and game over.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/Window/Event.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Input/InputStack.h"
#include "engine/Saves/Parts.h"
#include "game/Combat/CombatEvents.h"
#include "engine/Events/Event.h"
#include "engine/Core/Timing.h"
#include "game/Run/Simulation.h"
#include "game/Drawing/Starfield.h"
#include "game/Inventory/Inventory.h"
#include "game/Content/Catalog.h"
#include "game/Content/EntityFactory.h"
#include "game/Run/CurrentRun.h"
#include "game/Saves/SaveData.h"
#include "game/Scenes/RunViews.h"
#include "game/Scenes/SceneBase.h"
#include "game/World/Spawners.h"
#include "game/Run/Shop.h"
#include "game/Run/WaveSpawner.h"
#include "game/Screens/DebugOverlay.h"

namespace ms::combat {
    struct Health;
}

namespace ms::inventory {
    struct Pickup;
    struct PickupReach;
}

namespace ms::scenes {
    class SceneMain : public SceneBase {
        using State = run::CurrentRun::State;

        // the run, all of it that isn't in what plays it (below); init() starts a fresh one
        run::CurrentRun run;
        int bestScore = 0; // the save file's, or this session's for a run that isn't saved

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
        engine::core::FixedTimestep<run::SimulationStep> simulation;
        run::WaveSpawner waves;
        run::Shop shop;
        // what loot may drop and the shop may offer: what the save file has unlocked
        inventory::ItemFilter itemAvailable;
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

        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::scoped_connection> connections;
        drawing::Starfield starfield;
        screens::DebugOverlay debugOverlay;
        RunViews views; // over the world: the HUD, the shop, pause...
        // F3: save the next frame's render buffers as PNGs
        bool captureRequested = false;
        std::vector<sf::Vector2f> indicatorPositions; // reused every frame by drawEnemyIndicators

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
        // the run, keep it in run::CurrentRun (a plain struct, number, map...) and add a line there.
        void listRunParts();
        // everything about the run, the whole world included, as a run file holds it
        [[nodiscard]] saves::RunSave captureRun();
        // writes the run into its slot (with the play time so far); nothing for a run that isn't saved
        void saveRun();
        // carries on with a saved run in the freshly cleared world: what init() hasn't
        // already set up from it (the chunks, the ship's saved components, the parts)
        void restoreRun(const saves::RunSave& saved);
        // adds the play time since the last call to the save file (not written yet)
        void countPlayTime();
        // the ship was lost: the save file's records, and the slot's run is gone
        void recordRunLost();

        // ---- stats (saves/Stats.h, run::RunCounts) ----
        // adds to this run's counter and the save file's
        void count(std::string_view key, int amount = 1);
        // damage dealt by the ship, and taken by it (and by what)
        void onEntityDamaged(const combat::EntityDamaged& event);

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
        // what the views asked for since the last update (RunRequests)
        void runShopAction();
        void runPendingAction();

        void drawWorld(float elapsedTime);
        // arrows on the window edge pointing at enemies outside the view
        void drawEnemyIndicators();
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
