#ifndef METEORSHIP_SHADEREFFECTS_H
#define METEORSHIP_SHADEREFFECTS_H

#include <optional>
#include <vector>

#include "engine/Graphics/ShaderEffect.h"

namespace ms::engine::components {
    // Shaders an entity is drawn with. The newest timed effect wins while it runs (a
    // hit flash over a dissolve, say); otherwise the material, if any. Timed effects
    // are aged by ShaderEffectSystem and dropped when they finish.
    struct ShaderEffects {
        std::optional<graphics::ShaderEffect> material;
        std::vector<graphics::ShaderEffect> timed;

        [[nodiscard]] const graphics::ShaderEffect* current() const {
            if (!timed.empty()) return &timed.back();
            return material ? &*material : nullptr;
        }
    };
}

#endif //METEORSHIP_SHADEREFFECTS_H
