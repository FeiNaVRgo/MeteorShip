#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

// A run: the ship, the waves, the shop between them, and game over.

#include <optional>
#include <unordered_map>
#include <string>
#include <vector>

#include <boost/signals2/connection.hpp>

#include "Graphics/Starfield.h"
#include "Inventory/Inventory.h"
#include "SceneBase.h"
#include "SceneLogic/BestScore.h"
#include "SceneLogic/Catalog.h"
#include "SceneLogic/EntityFactory.h"
#include "SceneLogic/RunStats.h"
#include "SceneLogic/Shop.h"
#include "SceneLogic/Waves.h"
#include "Scripting/LuaScripts.h"
#include "UI/GameHud.h"
#include "UI/InventoryPanel.h"
#include "Utility/Math.h"
#include "Utility/Timing.h"

namespace ms::components {
    struct Health;
    struct Pickup;
    struct Transform;
}

namespace ms::systems {
    class AnimationSystem;
    class BehaviorSystem;
    class ChunkSystem;
    class CollisionSystem;
    class LightingSystem;
    class PickupSystem;
    class ShaderEffectSystem;
}

namespace ms::scene_logic::scenes {
    enum class GameState { Playing, Paused, GameOver };

    class SceneMain : public SceneBase {
        inventory::Inventory inventory;
        ui::InventoryPanel inventoryPanel{inventory};
        Catalog catalog;
        EntityFactory factory;
        // the inventory as loaded, put back at the start of every run so purchases
        // and pickups don't carry over into the next one
        inventory::Inventory::Loadout startingLoadout;

        utility::FixedTimestep<utility::SimulationStep> simulation;
        GameState state = GameState::Playing;
        std::optional<ecs::Entity> playerEntity;
        RunStats stats;
        BestScore bestScore;
        bool newBestScore = false;
        WaveDirector waves;
        std::vector<SpawnRequest> spawnRequests;
        // the wave file's Lua spawn functions by name, found on first use (cleared each run)
        std::unordered_map<std::string, scripting::LuaFunctionRef> spawnFunctions;
        int announcedWave = 0;

        // the shop between waves: it opens when a wave is cleared and holds the
        // next wave back until it is closed
        Shop shop;
        bool shopOpen = false;
        int shopWave = 0;        // the wave whose shop was last opened
        int scrap = 0;           // dropped by enemies, spent in the shop
        std::string shopMessage; // the last thing the shop said ("Bought ...")

        // buttons pressed in drawUI are carried out at the start of the next update,
        // so the scene is never torn down while Nuklear is still drawing it
        ui::RunMenuChoice pendingAction = ui::RunMenuChoice::None;
        std::optional<ui::ShopChoice> pendingShopAction;

        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::scoped_connection> connections;
        graphics::Starfield starfield;
        ui::GameHud hud;
        // smoothed timings for the debug overlay, in seconds
        utility::RunningAverage<float> frameTime, stepTime, behaviorTime, collisionTime, chunkTime;
        // owned by the world; stepped on its own during game over / read for the overlay
        systems::AnimationSystem* animationSystem = nullptr;
        systems::ShaderEffectSystem* shaderEffectSystem = nullptr;
        systems::LightingSystem* lightingSystem = nullptr;
        systems::BehaviorSystem* behaviorSystem = nullptr;
        systems::PickupSystem* pickupSystem = nullptr;
        systems::CollisionSystem* collisionSystem = nullptr;
        systems::ChunkSystem* chunkSystem = nullptr;
        // F3: save the next frame's render buffers as PNGs (see captureFrame)
        bool captureRequested = false;
        // reused every frame by drawEnemyIndicators
        std::vector<sf::Vector2f> indicatorPositions;

        void registerSystems();
        void subscribe();

        // calls handler for every event of type E until destroy()
        template<typename E, typename Handler>
        void listen(Handler&& handler);

        // the ship's parts, or nullptr while there is no ship
        [[nodiscard]] components::Health* playerHealth() const;
        [[nodiscard]] const components::Transform* playerTransform() const;
        [[nodiscard]] ui::HullReading playerHull() const;

        void createPlayer();
        void startWaves();
        // moves the world camera towards the player; snap jumps straight there
        void updateCamera(float elapsedTime, bool snap);
        // one fixed simulation step: systems, waves, then the events they raised
        void step(float deltaTime);
        void spawnWaveEnemies();
        // where a Lua spawn function puts this enemy; nullopt (logged once) when it can't say
        std::optional<sf::Vector2f> luaSpawnPosition(const SpawnRequest& request);
        void onEntityDied(const Event::EntityDied& event);
        // a destroyed rock: its scrap, and the smaller rocks it breaks into
        void onObstacleDestroyed(ecs::Entity obstacle, std::optional<sf::Vector2f> position);
        // score, kill count and the loot roll
        void onEnemyKilled(ecs::Entity enemy, const content::EnemyDefinition* definition,
                           std::optional<sf::Vector2f> position);
        // the pickup system hands over what the ship touched (or E picked up); true = taken
        bool collectPickup(const components::Pickup& pickup);
        // the inventory panel's throw: the item leaves the ship towards where the mouse let go
        void throwItem(const inventory::SlotAddress& source, sf::Vector2f releasedAt);
        // "Press E to pick up ..." and the item's card, next to the item the ship can reach
        void drawPickupPrompt(nk_context* ctx, sf::Vector2u window) const;
        void openShop();
        void runShopAction();
        void enterGameOver();
        void setPaused(bool paused);
        void runPendingAction();
        void drawWorld(float elapsedTime);
        // arrows on the window edge pointing at enemies outside the view
        void drawEnemyIndicators();
        // hands every queued world event to its listeners (removals, hits, deaths)
        void dispatchWorldEvents();

        [[nodiscard]] ui::DebugView debugView() const;
        // F1: a tag for each chunk on screen: its coordinates, generator and counts
        [[nodiscard]] std::vector<ui::ChunkLabel> chunkLabels() const;
        // F1: every chunk around the view and its state, for the chunk map panel
        [[nodiscard]] ui::ChunkMapView chunkMapView() const;

    public:
        explicit SceneMain(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI(nk_context* ctx) override;

        [[nodiscard]] GameState getState() const { return state; }
        [[nodiscard]] const RunStats& getStats() const { return stats; }
    };
}

#endif //METEORSHIP_SCENEMAIN_H
