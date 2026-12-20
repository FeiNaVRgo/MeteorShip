#ifndef METEORSHIP_LIGHT_H
#define METEORSHIP_LIGHT_H

#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include "engine/ECS/ComponentMark.h"
#include "engine/Files/JsonMarks.h"

namespace ms::engine::graphics {
    // how a timed light (a flash) fades over its duration (JSON / Lua "fade")
    enum class LightFade {
        Quadratic, // bright, then a quick fade (the default)
        Linear,    // evenly
        None       // full brightness until it ends
    };

    // A point light at the entity's position (plus offset, turned with the entity).
    // It brightens and tints everything around it; see Graphics/RenderPipeline.h. In JSON, a
    // "light" object gives what isn't hidden ("color", "intensity", "radius"...).
    struct MS_COMPONENT Light {
        sf::Color color = sf::Color::White;
        MS_JSON_NOT_NEGATIVE float intensity = 1.f; // 1 = doubles the brightness at the centre; up to ~3
        MS_JSON_NOT_NEGATIVE float radius = 120.f;  // px, where it fades to nothing
        sf::Vector2f offset{};                      // from the entity's origin, before rotation
        MS_JSON_NOT_NEGATIVE float flicker = 0.f;   // 0..1, random wobble of the intensity
        MS_JSON_HIDDEN float duration = 0.f;        // > 0: fades out over this many seconds, then is removed
        MS_JSON_HIDDEN float age = 0.f;
        MS_JSON_HIDDEN bool removeEntity = false;   // when it ends, remove the whole entity (flash lights)
        LightFade fade = LightFade::Quadratic;      // timed lights: how they fade out
    };
}

#endif //METEORSHIP_LIGHT_H
