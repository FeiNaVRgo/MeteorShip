#ifndef METEORSHIP_ACTIONTABLE_H
#define METEORSHIP_ACTIONTABLE_H

// What happens when something happens: each game action ("hit", "death", "fire", ...)
// maps to a list of effects — a shader on the entity, a full-screen shader, a flash of
// light, a sprite animation, a sound, or a Lua function. The defaults are in
// assets/effects/actions.json; an enemy, ship or spell can give its own "effects"
// object, whose lists replace the defaults for that entity. See SHADERS.md.

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Glsl.hpp>
#include <SFML/System/Vector2.hpp>

#include "Components/Light.h"
#include "Utility/StringMap.h"

namespace ms::utility::json {
    class Reader;
}

namespace ms::content {
    // A uniform as written in JSON: a number, [x, y], [x, y, z], [x, y, z, w], or the
    // name of a texture (resolved when the effect runs).
    struct UniformSpec {
        std::string name;
        std::variant<float, sf::Vector2f, sf::Vector3f, sf::Glsl::Vec4, std::string> value;
    };

    struct EffectSpec {
        enum class Kind {
            Shader,   // "shader": a timed shader on the entity
            Material, // "material": a shader the entity keeps
            Screen,   // "screen": a timed full-screen shader
            Light,    // "light": a flash of light that fades out
            Sprite,   // "sprite": a one-shot animation (like "Explosion")
            Sound,    // "sound": a file from assets/sounds
            Lua,      // "lua": a global Lua function(entity, x, y, action)
        };

        Kind kind = Kind::Shader;
        std::string name;        // shader, sprite, sound or Lua function
        float duration = 0.25f;  // seconds (shader, screen, light)
        float scale = 1.f;       // sprite
        float volume = 1.f;      // sound
        bool stack = false;      // screen: run alongside a running copy instead of restarting it
        std::vector<UniformSpec> uniforms;
        components::Light light; // light
    };

    using ActionTable = utility::StringMap<std::vector<EffectSpec>>;

    // {"hit": [effect, ...], "death": [...]} -> a table; throws (naming the file) on
    // a malformed entry
    [[nodiscard]] std::shared_ptr<const ActionTable> parseActionTable(const utility::json::Reader& actions);

    // One effect object ({"shader": ...}, {"screen": ...}, ...); throws when malformed.
    [[nodiscard]] EffectSpec parseEffect(const utility::json::Reader& effect);

    // `key` as a colour ([r, g, b], [r, g, b, a] in 0-255, or "#rrggbb"), or fallback
    [[nodiscard]] sf::Color parseColor(const utility::json::Reader& object, std::string_view key, sf::Color fallback);

    // The file's table, or an empty one when it is missing or broken (logged).
    [[nodiscard]] std::shared_ptr<const ActionTable> loadActionTable(const std::filesystem::path& path);

    // A "light" object: color ([r, g, b] 0-255, or "#rrggbb"), intensity, radius,
    // offset [x, y], flicker. Missing keys keep `defaults`.
    [[nodiscard]] components::Light parseLight(const utility::json::Reader& light, components::Light defaults = {});

    // The optional "light" key of an entity definition: an object, or false for none.
    // Returns nullopt when the key is missing, and a light with radius 0 for false.
    [[nodiscard]] std::optional<components::Light> optionalLight(const utility::json::Reader& definition);
}

#endif //METEORSHIP_ACTIONTABLE_H
