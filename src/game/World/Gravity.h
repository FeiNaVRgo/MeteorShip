#ifndef METEORSHIP_GRAVITY_H
#define METEORSHIP_GRAVITY_H

#include <algorithm>
#include <cmath>
#include <string>
#include "engine/ECS/ComponentMark.h"

namespace ms::world {
    // Pulls every Rigidbody around it towards it (GravitySystem): a black hole,
    // a planet, anything heavy enough to bend paths. Everything falls the same way, ships,
    // shots and rocks alike; a body steering with no max_acceleration just holds its course.
    struct MS_COMPONENT_WITH(.methods = true) GravityWell {
        float strength = 600.f; // px/s² at `radius`
        float radius = 60.f;    // px: the body's own size; the pull grows no more inside it
        float reach = 1500.f;   // px: nothing further out is pulled. It fades out over the last quarter
        // how fast the pull drops with distance: 1 like gravity in a flat world (1/r, felt
        // far out), 2 like in space (1/r², only felt close in)
        float falloff = 1.f;
        // only enemies feel it: not the ship, nor shots, rocks and loot (one the ship made)
        bool enemiesOnly = false;

        // the pull at `distance` px from the centre, in px/s² towards it
        [[nodiscard]] float pullAt(const float distance) const {
            if (distance >= reach || strength <= 0.f) return 0.f;
            const float body = std::max(radius, 1.f);
            float pull = strength * std::pow(body / std::max(distance, body), falloff);
            // fades out over the last quarter, so nothing is jolted at the edge
            const float fadeFrom = reach * 0.75f;
            if (distance > fadeFrom) {
                const float t = (distance - fadeFrom) / (reach - fadeFrom);
                pull *= 1.f - t * t * (3.f - 2.f * t);
            }
            return pull;
        }

        // how fast something `distance` px out must fly across the line to the centre to
        // circle it at that distance
        [[nodiscard]] float orbitSpeed(const float distance) const {
            return std::sqrt(pullAt(distance) * std::max(distance, 0.f));
        }
    };

    // Makes a GravityWell's radius an event horizon: whatever comes closer is swallowed
    // (GravitySystem). A black hole's.
    struct MS_COMPONENT Horizon {};

    // Bends the stars behind a GravityWell, as a black hole does (drawGravityLenses). Its
    // sizes count the well's radius, so the lens grows with it.
    struct MS_COMPONENT GravityLens {
        // where it bends starlight to: a star right behind it would show as a ring this far out
        float radius = 2.f;
        float reach = 8.f;  // where the bending stops
        std::string shader = "gravitational_lens";
    };
}

#endif //METEORSHIP_GRAVITY_H
