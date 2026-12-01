#ifndef METEORSHIP_LOOK_H
#define METEORSHIP_LOOK_H

// assets/effects/look.json: the game's art direction — colours, the sun, how lights
// show on empty space, and screen shaders that always run (colour grading, film grain,
// ...). The player's own choices (bloom, vignette, darkness, normal maps, ...) come from
// settings.json on top; see Game::applyGraphicsSettings and SHADERS.md.

#include <filesystem>
#include <vector>

#include "Content/ActionTable.h"
#include "Graphics/RenderPipeline.h"

namespace ms::content {
    struct Look {
        graphics::RenderPipeline::Settings settings;
        std::vector<EffectSpec> post; // "post": screen effects that run all the time
    };

    // The file's look over the defaults; the defaults alone (logged) when it is
    // missing or broken.
    [[nodiscard]] Look loadLook(const std::filesystem::path& path);
}

#endif //METEORSHIP_LOOK_H
