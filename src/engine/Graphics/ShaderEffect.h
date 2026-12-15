#ifndef METEORSHIP_SHADEREFFECT_H
#define METEORSHIP_SHADEREFFECT_H

// One use of a shader: which program, the uniforms it gets, and how long it lasts.
// Used on entities (graphics::ShaderEffects) and on the whole screen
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
// Entity shaders also get their entity's state (SpriteRenderSystem: speed, velocity, and a game's entityUniforms).
// Each of these is only set when the shader uses it (`uses`), so a shader declares just
// the ones it needs, and an effect's own value for any of them wins.
//
// Every effect using a shader shares its one program, whose uniforms keep their values:
// apply() puts back the defaults of what an earlier effect set and this one doesn't, so
// each effect sees its own uniforms over the shader's defaults (UniformTable).

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include <SFML/Graphics/Glsl.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/Graphics/ShaderUniforms.h"
#include "engine/Core/Log.h"

namespace ms::engine::graphics {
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
        // screen effects: an entity whose position becomes worldCenter every frame
        // (RenderPipeline::followEntities); NullEntity: it stays where it started
        ecs::Entity follow = ecs::NullEntity;
        int id = 0;                    // set by whoever stores it, for removal
        // the shader's uniforms (AssetManager::uniformsOf); nullptr when unknown
        UniformTable* uses = nullptr;

        // true when the shader is known to use this uniform
        [[nodiscard]] bool usesUniform(const std::string_view uniformName) const {
            return uses && uses->knows(uniformName);
        }

        // true when this effect gives the uniform a value of its own (JSON or Lua)
        [[nodiscard]] bool setsUniform(const std::string_view uniformName) const {
            return std::ranges::any_of(uniforms, [uniformName](const Uniform& uniform) { return uniform.name == uniformName; });
        }

        // Sets a value the game gives every shader that may use it (source, time,
        // resolution, an entity's health...), after apply(): skipped when the shader is
        // known not to use it or holds it already, and when the effect sets that uniform
        // itself (its own value wins).
        template<typename T>
        void setIfUsed(const std::string_view uniformName, const T& value) const {
            if (!shader || setsUniform(uniformName)) return;
            if (uses) uses->set(*shader, uniformName, value);
            else shader->setUniform(std::string(uniformName), value);
        }

        [[nodiscard]] float progress() const {
            return duration > 0.f ? std::clamp(elapsed / duration, 0.f, 1.f) : 0.f;
        }
        [[nodiscard]] bool finished() const { return duration > 0.f && elapsed >= duration; }

        void setUniform(const std::string& uniformName, UniformValue value) {
            // a typo, or a uniform the compiler dropped because the shader never reads it
            if (uses && !uses->mayUse(uniformName)) {
                log::writeOnce<log::Level::Warn>("uniform " + name + "." + uniformName,
                                                         "Shader '{}' doesn't use a uniform '{}'; it is ignored", name,
                                                         uniformName);
                return;
            }
            for (auto& uniform : uniforms) {
                if (uniform.name == uniformName) {
                    uniform.value = std::move(value);
                    return;
                }
            }
            uniforms.push_back({uniformName, std::move(value)});
        }

        // Readies the shader for this effect: the defaults back where an earlier effect
        // left its own values, then source, time, progress and this effect's own uniforms.
        // The caller sets the rest (setIfUsed) after it.
        void apply(const float time) const {
            if (!shader) return;
            if (uses) uses->restoreDefaults(*shader, [this](const std::string_view n) { return setsUniform(n); });
            setIfUsed("source", sf::Shader::CurrentTexture);
            setIfUsed("time", time);
            setIfUsed("progress", progress());
            for (const auto& [uniformName, value] : uniforms) {
                std::visit([&](const auto& v) {
                    using V = std::decay_t<decltype(v)>;
                    if constexpr (std::is_same_v<V, const sf::Texture*>) {
                        if (v) setOwn(uniformName, *v);
                    } else {
                        setOwn(uniformName, v);
                    }
                }, value);
            }
        }

    private:
        template<typename T>
        void setOwn(const std::string& uniformName, const T& value) const {
            if (uses) uses->set(*shader, uniformName, value, true);
            else shader->setUniform(uniformName, value);
        }
    };
}

#endif //METEORSHIP_SHADEREFFECT_H
