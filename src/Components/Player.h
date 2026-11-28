//
// Created by iformat on 10/10/26.
//

#ifndef METEORSHIP_PLAYER_H
#define METEORSHIP_PLAYER_H

namespace ms::components {
    // Ship handling, read from assets/ships/player_ship.json.
    struct Player {
        float thrust = 320.f;        // px/s² forward while W is held
        float reverseThrust = 140.f; // px/s² backward while S is held
        float turnRate = 180.f;      // degrees per second for A / D
        float maxSpeed = 280.f;      // px/s
    };
}

#endif //METEORSHIP_PLAYER_H
