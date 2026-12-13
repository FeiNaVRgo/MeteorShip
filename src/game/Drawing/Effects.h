#ifndef METEORSHIP_EFFECTS_H
#define METEORSHIP_EFFECTS_H

#include <string_view>

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ECS.h"

namespace ms::engine {
    class World;
}
namespace ms::systems {
    // Spawns a one-shot animation (a sprite asset with "loop": false, such as
    // "Explosion" or "Impact") at a world position, glowing at `glow` (Drawable::glow).
    // It removes itself when it ends. A missing asset is logged once and nothing is
    // spawned.
    void spawnEffect(engine::World& world, std::string_view spriteName, sf::Vector2f position, float scale = 1.f,
                     float glow = 1.f);

    // Plays a sound from assets/sounds through the game's AudioManager.
    void playSound(engine::World& world, std::string_view name, float volume = 1.f);

    // Draws the entity in `color` for `duration` seconds, glowing at least `glow` (the
    // "tint" effect, which the hit flash uses). Needs a Drawable; a newer tint replaces
    // a running one.
    void tintEntity(engine::World& world, engine::ecs::Entity entity, sf::Color color, float duration, float glow);

    // Makes the entity blink for `duration` seconds: `rate` times a second it switches
    // between its normal opacity and `alpha` of it (the "blink" effect). Needs a Drawable.
    void blinkEntity(engine::World& world, engine::ecs::Entity entity, float alpha, float duration, float rate);
}

#endif //METEORSHIP_EFFECTS_H
