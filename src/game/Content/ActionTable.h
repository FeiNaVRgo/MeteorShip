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

#include "engine/Graphics/Light.h"
#include "engine/Core/StringMap.h"

namespace ms::engine::files::json {
    class Reader;
}
namespace ms::engine::scripting {
    class ScriptManager;
    class LuaFunctionRef;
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
            Lua,      // "lua": a Lua function(entity, x, y, action, details), see EffectScripts
            Tint,     // "tint": the entity drawn in a colour for a moment (the hit flash)
            Blink,    // "blink": the entity blinks (by default while it can't be hurt)
        };

        Kind kind = Kind::Shader;
        std::string name;        // shader, sprite, sound or Lua function
        // lua: the script the function is in ("script", else the definition's own
        // "script"); empty = the shared globals
        std::string script;
        // lua: the function, found when the table was loaded (never null for Lua)
        std::shared_ptr<const engine::scripting::LuaFunctionRef> function;
        float duration = 0.25f;  // seconds (shader, screen, light, tint, blink)
        // false when the JSON left "duration" out: a blink then lasts while the entity
        // is invulnerable
        bool durationSet = false;
        float scale = 1.f;       // sprite
        float volume = 1.f;      // sound
        float glow = 1.f;        // sprite: how much it blooms; tint: at least this much glow
        sf::Color color = sf::Color::White; // tint
        float alpha = 0.35f;     // blink: opacity while dimmed, 0-1
        float rate = 10.f;       // blink: switches per second
        bool stack = false;      // screen: run alongside a running copy instead of restarting it
        bool follow = false;     // screen: its centre follows the subject as it moves
        std::vector<UniformSpec> uniforms;
        engine::graphics::Light light; // light
    };

    using ActionTable = engine::core::StringMap<std::vector<EffectSpec>>;
    // The game's action table as a world finds it (World::service): the pointer the game
    // holds, so a world always sees the table F5 loaded last.
    using SharedActionTable = std::shared_ptr<const ActionTable>;

    // Where "lua" effects find their function: the effect's own "script", else
    // defaultScript (the "script" of the enemy, ship or spell the table belongs to),
    // else the shared globals. A named script is loaded with the table and must define
    // the function; a global may be defined later (by main.lua or the console).
    // Without a manager, "lua" effects are refused.
    struct EffectScripts {
        engine::scripting::ScriptManager* manager = nullptr;
        std::string defaultScript;
    };

    // {"hit": [effect, ...], "death": [...]} -> a table; throws (naming the file) on
    // a malformed entry or a "lua" effect whose script or function is missing
    [[nodiscard]] std::shared_ptr<const ActionTable> parseActionTable(const engine::files::json::Reader& actions,
                                                                      const EffectScripts& scripts);

    // One effect object ({"shader": ...}, {"screen": ...}, ...); throws when malformed.
    [[nodiscard]] EffectSpec parseEffect(const engine::files::json::Reader& effect, const EffectScripts& scripts);

    // `key` as a colour ([r, g, b], [r, g, b, a] in 0-255, or "#rrggbb"), or fallback
    [[nodiscard]] sf::Color parseColor(const engine::files::json::Reader& object, std::string_view key, sf::Color fallback);

    // The file's table, or an empty one when it is missing or broken (logged).
    [[nodiscard]] std::shared_ptr<const ActionTable> loadActionTable(const std::filesystem::path& path,
                                                                     const EffectScripts& scripts);

    // A "light" object: color ([r, g, b] 0-255, or "#rrggbb"), intensity, radius,
    // offset [x, y], flicker, fade ("quadratic", "linear", "none"). Missing keys keep `defaults`.
    [[nodiscard]] engine::graphics::Light parseLight(const engine::files::json::Reader& light, engine::graphics::Light defaults = {});

    // The optional "light" key of an entity definition: an object, or false for none.
    // Returns nullopt when the key is missing, and a light with radius 0 for false.
    [[nodiscard]] std::optional<engine::graphics::Light> optionalLight(const engine::files::json::Reader& definition);
}

#endif //METEORSHIP_ACTIONTABLE_H
