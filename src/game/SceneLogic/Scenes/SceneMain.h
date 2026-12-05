#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

// A run: the ship, the waves, the shop between them, and game over.

#include <optional>
#include <string>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Utility/Timing.h"
#include "game/Graphics/Starfield.h"
#include "game/Inventory/Inventory.h"
#include "game/SceneLogic/BestScore.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/EntityFactory.h"
#include "game/SceneLogic/RunStats.h"
#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/SceneLogic/Shop.h"
#include "game/SceneLogic/WaveSpawner.h"
#include "game/UI/DebugOverlay.h"
#include "game/UI/GameHud.h"
#include "game/UI/InventoryPanel.h"

namespace ms::components {
    struct Health;
    struct Pickup;
    struct PickupReach;
}

namespace ms::scene_logic::scenes {
    class SceneMain : public SceneBase {
        enum class State { Playing, Paused, GameOver };

        inventory::Inventory inventory;
        ui::InventoryPanel inventoryPanel{inventory};
        Catalog catalog;
        EntityFactory factory;
        // the inventory as loaded, put back at the start of every run so purchases
        // and pickups don't carry over into the next one
        inventory::Inventory::Loadout startingLoadout;

        // the run; init() starts all of it over
        engine::utility::FixedTimestep<engine::utility::SimulationStep> simulation;
        State state = State::Playing;
        engine::ecs::Entity player = engine::ecs::NullEntity; // the ship, while there is one
        RunStats stats;
        BestScore bestScore;
        bool newBestScore = false;
        WaveSpawner waves;
        int scrap = 0; // dropped by enemies, spent in the shop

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

        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::scoped_connection> connections;
        graphics::Starfield starfield;
        ui::GameHud hud;
        ui::DebugOverlay debugOverlay;
        // F3: save the next frame's render buffers as PNGs
        bool captureRequested = false;
        // reused every frame by drawEnemyIndicators
        std::vector<sf::Vector2f> indicatorPositions;

        // the world's systems, in the order they run; the world keeps them
        void registerSystems();
        // Lua's world:spawn_enemy, world:spawn_obstacle and world:spawn_scrap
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

        void createPlayer();
        // moves the world camera towards the ship; snap jumps straight there
        void updateCamera(float elapsedTime, bool snap);
        // one fixed simulation step: systems, the events they raised, then the waves
        void step(float deltaTime);
        // an enemy's score and loot, a rock's scrap and pieces, and the "death" action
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
        void drawPickupPrompt(nk_context* ctx, sf::Vector2u window) const;
        // hands every queued world event to its listeners (removals, hits, deaths)
        void dispatchWorldEvents();

    public:
        SceneMain(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI(nk_context* ctx) override;
    };
}

#endif //METEORSHIP_SCENEMAIN_H
