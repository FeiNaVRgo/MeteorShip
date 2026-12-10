#ifndef METEORSHIP_LOOK_H
#define METEORSHIP_LOOK_H

// assets/effects/look.json: the game's art direction — colours, the sun, how lights
// show on empty space, the colour grading, and screen shaders that always run (film
// grain, ...). The player's own choices (bloom, vignette, darkness, normal maps, ...) come from
// settings.json on top; see Game::applyGraphicsSettings and SHADERS.md.

#include <filesystem>
#include <optional>
#include <vector>

#include "game/Content/ActionTable.h"
#include "engine/Graphics/RenderPipeline.h"

namespace ms::content {
    // how things lying in space look ("scrap" and "loot" in look.json)
    struct PickupsLook {
        sf::Color scrapColor{255, 205, 70}; // "scrap": { "color" }: the diamond
        float scrapGlow = 1.5f;             // "scrap": { "glow" }
        float lootGlow = 1.5f;              // "loot": { "glow" }: dropped spells
    };

    struct Look {
        engine::graphics::RenderPipeline::Settings settings;
        std::vector<EffectSpec> post; // "post": screen effects that run all the time
        // "sky": the shader that draws space behind the world (graphics/Starfield.h); without
        // one, plain points
        std::optional<EffectSpec> sky;
        PickupsLook pickups;
    };

    // The file's look over the defaults; the defaults alone (logged) when it is
    // missing or broken.
    [[nodiscard]] Look loadLook(const std::filesystem::path& path);
}

#endif //METEORSHIP_LOOK_H
