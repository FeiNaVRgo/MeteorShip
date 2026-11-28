//
// Created by iformat on 10/15/26.
//

#ifndef METEORSHIP_SCENEMAIN_H
#define METEORSHIP_SCENEMAIN_H

#include <optional>
#include <vector>

#include <boost/signals2/connection.hpp>

#include "Inventory/Inventory.h"
#include "SceneBase.h"
#include "Utility/CustomEntityLoader.h"
#include "Utility/Starfield.h"

namespace ms::scene_logic::scenes {
    class SceneMain : public SceneBase {
        inventory::Inventory inventory{
            inventory::DefaultSpellSlotCount,
            inventory::DefaultTurretMountCount
        };
        std::vector<utility::CustomEnemyDefinition> enemyDefinitions;
        float simulationAccumulator = 0.f;
        std::optional<ecs::Entity> playerEntity;
        bool playerDead = false;
        // every signal connection made in init(); all are dropped in destroy()
        std::vector<boost::signals2::connection> connections;
        utility::Starfield starfield;

        // moves the world camera towards the player; snap jumps straight there
        void updateCamera(float elapsedTime, bool snap);

    public:
        explicit SceneMain(Game& game, std::string name);

        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;

        void createPlayer();

        void createEnemy();
        // hands every queued world event to its listeners (removals, hits, deaths)
        void dispatchWorldEvents();
        void createEnemy(const utility::CustomEnemyDefinition& definition);

    };
}

#endif //METEORSHIP_SCENEMAIN_H
