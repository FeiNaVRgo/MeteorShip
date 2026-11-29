//
// Created by iformat on 10/15/26.
//

#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include <boost/signals2/connection.hpp>

#include "Inventory/Inventory.h"
#include "SceneBase.h"
#include "SceneLogic/Shop.h"
#include "SceneLogic/Waves.h"
#include "Utility/CustomEntityLoader.h"
#include "Utility/Starfield.h"

namespace ms::systems {
    class AnimationSystem;
    class BehaviorSystem;
    class CollisionSystem;
}

namespace ms::scene_logic::scenes {
    enum class GameState { Playing, Paused, GameOver };

    // what this run has achieved so far; the game over panel shows it
    struct RunStats {
        int score = 0;
        int kills = 0;
        float timeSurvived = 0.f;
    };

    class SceneMain : public SceneBase {
        // a button pressed in drawUI, carried out at the start of the next update
        // (so the scene is never torn down while Nuklear is still drawing it)
        enum class PendingAction { None, Resume, Restart, MainMenu };
        // a shop button, also carried out at the start of the next update
        struct ShopAction {
            enum class Kind { Buy, Repair, Reroll, Close } kind;
            std::size_t offer = 0;
        };

        inventory::Inventory inventory{
            inventory::DefaultSpellSlotCount,
            inventory::DefaultTurretMountCount
        };
        std::vector<utility::CustomEnemyDefinition> enemyDefinitions;
        // every loaded spell by id (loot and turret decks copy from here)
        std::unordered_map<std::string, inventory::Spell> spellsById;
        int announcedWave = 0;
        bool warnedInventoryFull = false;
        // every loaded turret with its spells in place, by id; enemies get copies
        std::unordered_map<std::string, inventory::Turret> enemyTurrets;
        float simulationAccumulator = 0.f;
        std::optional<ecs::Entity> playerEntity;
        GameState state = GameState::Playing;
        PendingAction pendingAction = PendingAction::None;
        RunStats stats;
        int bestScore = 0;
        bool newBestScore = false;
        WaveDirector waves;
        // the shop between waves (F10): it opens when a wave is cleared and holds the
        // next wave back until it is closed
        Shop shop;
        bool shopOpen = false;
        int shopWave = 0;             // the wave whose shop was last opened
        int scrap = 0;                // dropped by enemies, spent in the shop
        std::string shopMessage;      // the last thing the shop said ("Bought ...")
        std::optional<ShopAction> pendingShopAction;
        // the inventory as loaded, put back at the start of every run so purchases
        // and pickups don't carry over into the next one
        inventory::Inventory::Loadout startingLoadout;
        std::vector<SpawnRequest> spawnRequests;
        std::mt19937 random{std::random_device{}()};
        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::connection> connections;
        utility::Starfield starfield;
        // smoothed timings for the debug overlay, in seconds
        float averageFrameTime = 0.f;
        float averageStepTime = 0.f;
        float averageBehaviorTime = 0.f;
        float averageCollisionTime = 0.f;
        // owned by the world; stepped on its own during game over
        systems::AnimationSystem* animationSystem = nullptr;
        systems::BehaviorSystem* behaviorSystem = nullptr;
        systems::CollisionSystem* collisionSystem = nullptr;

        // reused every frame by drawEnemyIndicators
        std::vector<sf::Vector2f> indicatorPositions;

        // arrows on the window edge pointing at enemies outside the view
        void drawEnemyIndicators();
        // moves the world camera towards the player; snap jumps straight there
        void updateCamera(float elapsedTime, bool snap);
        // one fixed simulation step: systems, waves, then the events they raised
        void step(float deltaTime);
        void spawnWaveEnemies();
        [[nodiscard]] sf::Vector2f spawnPosition(const SpawnRequest& request);
        [[nodiscard]] const utility::CustomEnemyDefinition* findEnemyDefinition(const std::string& id) const;
        // score, kill count and the loot roll
        void onEnemyKilled(ecs::Entity enemy, const utility::CustomEnemyDefinition* definition,
                           std::optional<sf::Vector2f> position);
        void spawnPickup(const std::string& spellId, sf::Vector2f position);
        void spawnScrap(int value, sf::Vector2f position);
        void openShop();
        void runShopAction();
        // spins, expires and collects dropped spells
        void updatePickups(float deltaTime);
        void enterGameOver();
        void setPaused(bool paused);
        void runPendingAction();

        void loadBestScore();
        void saveBestScore() const;

        void drawHud(struct nk_context* ctx) const;
        // F1: numbers for chasing performance problems, next to the outlines
        void drawDebugOverlay(struct nk_context* ctx) const;
        void drawMenuPanel(struct nk_context* ctx);
        void drawShopPanel(struct nk_context* ctx);

    public:
        explicit SceneMain(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI(nk_context* ctx) override;

        [[nodiscard]] GameState getState() const { return state; }
        [[nodiscard]] const RunStats& getStats() const { return stats; }

        void createPlayer();

        // hands every queued world event to its listeners (removals, hits, deaths)
        void dispatchWorldEvents();
        void createEnemy(const utility::CustomEnemyDefinition& definition, sf::Vector2f position,
                         float healthScale = 1.f);

    };
}

#endif //METEORSHIP_SCENEMAIN_H
