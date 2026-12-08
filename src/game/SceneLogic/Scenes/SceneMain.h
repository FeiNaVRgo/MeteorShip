#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

// A run: the ship, the waves, the shop between them, and game over.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Utility/Timing.h"
#include "game/Graphics/Starfield.h"
#include "game/Inventory/Inventory.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/EntityFactory.h"
#include "game/SceneLogic/RunStats.h"
#include "game/SceneLogic/Saves/SaveData.h"
#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/SceneLogic/Shop.h"
#include "game/SceneLogic/WaveSpawner.h"
#include "game/UI/DebugOverlay.h"
#include "game/UI/UiViews.h"

namespace ms::components {
    struct Health;
    struct Pickup;
    struct PickupReach;
}

namespace ms::scene_logic::scenes {
    class SceneMain : public SceneBase {
        enum class State { Playing, Paused, GameOver };

        inventory::Inventory inventory;
        const Catalog& catalog; // the game's
        EntityFactory factory;
        // the inventory with nothing in it, put back at the start of every run before the
        // pilot's kit goes in, so purchases and pickups don't carry over into the next one
        inventory::Inventory::Loadout emptyLoadout;
        // who flies this run (pilots.define); empty when there are no pilots at all
        std::string pilotId;

        // the run; init() starts all of it over
        engine::utility::FixedTimestep<engine::utility::SimulationStep> simulation;
        State state = State::Playing;
        engine::ecs::Entity player = engine::ecs::NullEntity; // the ship, while there is one
        RunStats stats;
        int bestScore = 0; // the save file's, or this session's for a run that isn't saved
        bool newBestScore = false;
        // where this run is saved (RunSetup when it started); -1 when it isn't
        int runProfile = -1;
        int runSlot = -1;
        std::uint64_t runSeed = 0;
        int savedWave = 0;          // the last wave the run was saved after
        float timeCounted = 0.f;    // of stats.timeSurvived, what is in the save file's play time
        WaveSpawner waves;
        int scrap = 0; // dropped by enemies, spent in the shop
        // what loot may drop and the shop may offer: what the save file has unlocked
        LootAvailability lootAvailable;
        // "Unlocked: ..." news on screen, newest last
        struct Toast {
            std::string text;
            float timeLeft = 0.f;
        };
        std::vector<Toast> toasts;
        float scrapFraction = 0.f; // what the pilot's scrap_gain added beyond whole pieces, so far

        // the shop between waves: it opens when a wave is cleared and holds the
        // next wave back until it is closed
        Shop shop;
        bool shopOpen = false;
        int shopWave = 0;        // the wave whose shop was last opened
        std::string shopMessage; // the last thing the shop said ("Bought ...")

        // buttons pressed in drawUI are carried out at the start of the next update,
        // so the scene is never torn down while Nuklear is still drawing it
        ui::RunMenuChoice pendingAction = ui::RunMenuChoice::None;
        std::optional<ui::ShopChoice> pendingShopAction;
        // items dragged out of the loadout, to throw into space
        std::vector<ui::ThrowRequest> pendingThrows;
        // TAB: every slot, drag and drop (the game keeps running)
        bool loadoutOpen = false;

        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::scoped_connection> connections;
        graphics::Starfield starfield;
        ui::DebugOverlay debugOverlay;
        // F3: save the next frame's render buffers as PNGs
        bool captureRequested = false;
        // reused every frame by drawEnemyIndicators and drawUI
        std::vector<sf::Vector2f> indicatorPositions;
        std::vector<ui::AbilityReading> abilityReadings;

        // the world's systems, in the order they run; the world keeps them
        void registerSystems();
        // Lua's world:spawn_enemy, world:spawn_body and world:spawn_scrap
        void installSpawners();
        void subscribe();
        // calls handler for every event of type E until destroy()
        template<typename E, typename Handler>
        void listen(Handler&& handler);

        // the ship's health, position and pickup reach; nullptr / nullopt while there is no ship
        [[nodiscard]] components::Health* playerHealth() const;
        [[nodiscard]] std::optional<sf::Vector2f> playerPosition() const;
        [[nodiscard]] components::PickupReach* playerReach() const;
        [[nodiscard]] ui::HullReading playerHull() const;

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
        // everything about the run, the whole world included, as a run file holds it
        [[nodiscard]] saves::RunSave captureRun();
        // writes the run into its slot (with the play time so far); nothing for a run that isn't saved
        void saveRun();
        // carries on with a saved run in the freshly cleared world: what init() hasn't
        // already set up from it (the ship, the chunks, the waves, the shop, the counters)
        void restoreRun(const saves::RunSave& run);
        // the ship as it was saved: where it was, its hull, its pilot's stats and abilities
        void restoreShip(const saves::ShipSave& saved);
        // adds the play time since the last call to the save file (not written yet)
        void countPlayTime();
        // the ship was lost: the save file's records, and the slot's run is gone
        void recordRunLost();

        // ---- unlocks (saves/Unlocks.h, unlocks.rule) ----
        // whether loot and the shop may give it: open from the start, or unlocked
        [[nodiscard]] bool isAvailable(LootDrop::Kind kind, std::string_view id) const;
        // runs the unlock rules for this run's save file; what they unlock is announced
        void checkUnlocks();
        // the save file's news as toasts, with the "unlock" action
        void announceUnlocks();
        // notes in the save file that the player had it (the collection shows it as found)
        void markFound(std::string_view kind, std::string_view id);
        void markFound(const inventory::Spell& spell);
        void markFound(const inventory::Turret& turret);
        // where a roll of loot happens: the wave, how far out `position` is, and whether it
        // was dropped by something in space (a chunk's) rather than by a wave
        [[nodiscard]] LootContext lootContext(sf::Vector2f position, bool inSpace) const;
        // the shop's offers: the "shop" loot table at the wave's tier, different items
        [[nodiscard]] std::vector<std::pair<ShopItemKind, std::string>> pickShopOffers(std::size_t count) const;
        // the pilot's on_kill / on_wave_started (components::PilotHooks), if it has one
        void runPilotHook(engine::ecs::Entity victim, int wave, bool kill);
        // moves the world camera towards the ship; snap jumps straight there
        void updateCamera(float elapsedTime, bool snap);
        // one fixed simulation step: systems, the events they raised, then the waves
        void step(float deltaTime);
        // an enemy's score and loot, a body kind's on_death, and the "death" action
        void onEntityDied(const engine::Event::EntityDied& event);
        // the pickup system hands over what the ship touched (or E picked up); true = taken
        bool collectPickup(const components::Pickup& pickup);
        // the inventory panel's throw: the item leaves the ship towards where the mouse let go
        void throwItem(const inventory::SlotAddress& source, sf::Vector2f releasedAt);
        void enterGameOver();
        void setPaused(bool paused);

        void openShop();
        // puts a bought item into the inventory; false when there's no room for it
        bool deliver(const ShopItem& item);
        void runShopAction();
        void runPendingAction();

        void drawWorld(float elapsedTime);
        // arrows on the window edge pointing at enemies outside the view
        void drawEnemyIndicators();
        // "Press E to pick up ..." and the item's card, next to the item the ship can reach
        void drawPickupPrompt(ui::Ui& ui) const;
        // hands every queued world event to its listeners (removals, hits, deaths)
        void dispatchWorldEvents();

    public:
        SceneMain(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENEMAIN_H
