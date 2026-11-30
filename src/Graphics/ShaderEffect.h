#ifndef METEORSHIP_SHADEREFFECT_H
#define METEORSHIP_SHADEREFFECT_H

// One use of a shader: which program, the uniforms it gets, and how long it lasts.
// Used on entities (components::ShaderEffects) and on the whole screen
// (RenderPipeline::addScreenEffect). See SHADERS.md.
//
// Every shader gets these on top of its own uniforms:
//   source    the image being drawn (the sprite, or the screen for screen effects)
//   time      seconds since the game started (for animated looks)
//   progress  0 -> 1 over the effect's duration (0 for effects without one)
// Screen effects also get:
//   resolution  the screen size in pixels
//   center      where the effect happened, in the same 0..1 space as gl_TexCoord
//               (the middle of the screen when it has no position)

#include <algorithm>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include <SFML/Graphics/Glsl.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>

namespace ms::graphics {
    using UniformValue = std::variant<float, sf::Vector2f, sf::Vector3f, sf::Glsl::Vec4, const sf::Texture*>;

    struct Uniform {
        std::string name;
        UniformValue value;
    };

    struct ShaderEffect {
        std::string name;              // the shader asset's name, e.g. "shockwave"
        sf::Shader* shader = nullptr;  // owned by the AssetManager
        std::vector<Uniform> uniforms;
        float duration = 0.f;          // seconds; 0 = until removed
        float elapsed = 0.f;
        std::optional<sf::Vector2f> worldCenter; // screen effects: where it happened
        int id = 0;                    // set by whoever stores it, for removal

        [[nodiscard]] float progress() const {
            return duration > 0.f ? std::clamp(elapsed / duration, 0.f, 1.f) : 0.f;
        }
        [[nodiscard]] bool finished() const { return duration > 0.f && elapsed >= duration; }

        void setUniform(const std::string& uniformName, UniformValue value) {
            for (auto& uniform : uniforms) {
                if (uniform.name == uniformName) {
                    uniform.value = std::move(value);
                    return;
                }
            }
            uniforms.push_back({uniformName, std::move(value)});
        }

        // source, time, progress and this effect's own uniforms
        void apply(const float time) const {
            if (!shader) return;
            shader->setUniform("source", sf::Shader::CurrentTexture);
            shader->setUniform("time", time);
            shader->setUniform("progress", progress());
            for (const auto& [uniformName, value] : uniforms) {
                std::visit([&](const auto& v) {
                    using V = std::decay_t<decltype(v)>;
                    if constexpr (std::is_same_v<V, const sf::Texture*>) {
                        if (v) shader->setUniform(uniformName, *v);
                    } else {
                        shader->setUniform(uniformName, v);
                    }
                }, value);
            }
        }
    };
}

#endif //METEORSHIP_SHADEREFFECT_H
