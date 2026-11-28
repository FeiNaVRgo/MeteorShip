//
// Created by iformat on 10/20/26.
//

#ifndef METEORSHIP_ENEMY_H
#define METEORSHIP_ENEMY_H

namespace ms::components {
    struct Enemy {
        // damage dealt to the player on touch (JSON "contact_damage")
        float contactDamage = 10.f;
        // points awarded for the kill (JSON "score")
        int scoreValue = 10;
    };
}

#endif //METEORSHIP_ENEMY_H
