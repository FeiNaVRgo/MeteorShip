#ifndef METEORSHIP_TINT_H
#define METEORSHIP_TINT_H

// The sprite effects the game's actions use (actions.json "tint" and "blink", see
// Effects.h). They are the game's: its DrawingSystem draws them (adjustLook) and
// TintSystem runs them out, removing each when its time is up.

#include <SFML/Graphics/Color.hpp>

#include "engine/ECS/ComponentMark.h"

namespace ms::drawing {
    // A "tint" (the hit flash): for timeLeft seconds the sprite is drawn in `color` and
    // glows at least `glow`. Lua: ecs:add_tint(entity) with time_left, color, glow.
    struct MS_COMPONENT Tint {
        float timeLeft = 0.f;
        sf::Color color{255, 90, 90};
        float glow = 1.f;
    };

    // A "blink" (the ship while it can't be hurt, a pickup about to vanish): for timeLeft
    // seconds the sprite switches `rate` times a second between its normal opacity and
    // `alpha` of it. A shape is drawn see-through, without its glow, in the dim half.
    struct MS_COMPONENT Blink {
        float timeLeft = 0.f;
        float alpha = 0.35f;
        float rate = 10.f;
    };
}

#endif //METEORSHIP_TINT_H
