#ifndef METEORSHIP_ENEMYWEAPONS_H
#define METEORSHIP_ENEMYWEAPONS_H

#include <vector>

#include "Inventory/Turret.h"

namespace ms::components {
    // Turrets an enemy fires at the player (enemy JSON "turrets"). Each enemy has its
    // own copies, so cooldowns and mana are per enemy. EnemyWeaponSystem aims and fires.
    struct EnemyWeapons {
        std::vector<inventory::Turret> turrets;
        float range = 320.f; // px; the enemy only shoots when the player is this close
    };
}

#endif //METEORSHIP_ENEMYWEAPONS_H
