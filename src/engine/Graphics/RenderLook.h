#ifndef METEORSHIP_RENDERLOOK_H
#define METEORSHIP_RENDERLOOK_H

// The art direction a game gives the render pipeline in a look file (MeteorShip:
// assets/effects/look.json, SHADERS.md): the colour of empty space, ambient light, the sun,
// how lights show on the background, the colour grading and the pixel grid. Keys the file
// leaves out keep what `settings` held; a game reads its own keys from the same file.
//
//   "background_color", "ambient_color"         "#rrggbb" or [r, g, b]
//   "scatter", "background_light", "glow_strength", "light_height", "pixel_size" (1-8)
//   "sun":   { "color", "intensity", "angle", "height" }
//   "grade": { "contrast", "saturation", "brightness", "tint": [r, g, b] }

#include "engine/Graphics/RenderPipeline.h"

namespace ms::engine::files::json {
    class Reader;
}

namespace ms::engine::graphics {
    // throws std::runtime_error (naming the file) for a value of the wrong kind
    void readRenderLook(const files::json::Reader& look, RenderPipeline::Settings& settings);
}

#endif //METEORSHIP_RENDERLOOK_H
