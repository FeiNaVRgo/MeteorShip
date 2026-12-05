#ifndef METEORSHIP_SHADER_UNIFORMS_H
#define METEORSHIP_SHADER_UNIFORMS_H

// Which uniforms a compiled shader really uses, as OpenGL reports them. SFML prints
// "Uniform ... not found in shader" every time a value is set that the shader doesn't
// use (or that the compiler optimised away), so the game sets optional values (time,
// progress, an entity's health...) only on shaders that use them. See ShaderEffect.

#include <optional>
#include <string>
#include <unordered_set>

#include <SFML/Graphics/Shader.hpp>

namespace ms::engine::graphics {
    // names as GLSL writes them ("color"; an array "weights" without its "[0]")
    using UniformNames = std::unordered_set<std::string>;

    // The shader's active uniforms, or nullopt when OpenGL can't say (no GL functions,
    // or an answer that can't be right); callers then set everything, as before.
    // Needs the game's GL context to be active, as loading the shader does.
    [[nodiscard]] std::optional<UniformNames> activeUniforms(const sf::Shader& shader);
}

#endif //METEORSHIP_SHADER_UNIFORMS_H
