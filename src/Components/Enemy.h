//
// Created by iformat on 10/20/26.
//

#ifndef METEORSHIP_ENEMY_H
#define METEORSHIP_ENEMY_H

#include <string>

namespace ms::components {
    struct Enemy {
        // id of the enemy definition it was made from (loot and sounds are looked up by it)
        std::string definitionId;
        // damage dealt to the player on touch (JSON "contact_damage")
        float contactDamage = 10.f;
        // points awarded for the kill (JSON "score")
        int scoreValue = 10;
    };
}

#endif //METEORSHIP_ENEMY_H
