#ifndef METEORSHIP_EFFECTS_H
#define METEORSHIP_EFFECTS_H

#include <string_view>

#include <SFML/System/Vector2.hpp>

#include "ECS/ECS.h"

namespace ms {
    class World;
}

namespace ms::systems {
    // How long a hit entity is drawn tinted (seconds).
    inline constexpr float HitFlashTime = 0.12f;

    // Spawns a one-shot animation (a sprite asset with "loop": false, such as
    // "Explosion" or "Impact") at a world position. It removes itself when it ends.
    // A missing asset is logged once and nothing is spawned.
    void spawnEffect(World& world, std::string_view spriteName, sf::Vector2f position, float scale = 1.f);

    // Plays a sound from assets/sounds through the game's AudioManager.
    void playSound(World& world, std::string_view name, float volume = 1.f);

    // Starts the hit flash on an entity that has a Drawable.
    void flashEntity(World& world, ecs::Entity entity);
}

#endif //METEORSHIP_EFFECTS_H
