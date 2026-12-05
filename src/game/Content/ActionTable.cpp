#include "game/Content/ActionTable.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <utility>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"

namespace ms::content {
    namespace json = engine::utility::json;

    namespace {
        std::uint8_t colorChannel(const json::Value& value, const std::string& field, const std::string& where) {
            const int channel = json::as<int>(value, field, where);
            if (channel < 0 || channel > 255) json::fail("'" + field + "' channels must be 0-255", where);
            return static_cast<std::uint8_t>(channel);
        }

        // [r, g, b], [r, g, b, a] (0-255) or "#rrggbb"
        sf::Color parseColorValue(const json::Value& value, const std::string& field, const std::string& where) {
            if (value.is_string()) {
                const auto& text = value.as_string();
                unsigned rgb = 0;
                if (text.size() != 7 || text[0] != '#' ||
                    std::from_chars(text.data() + 1, text.data() + 7, rgb, 16).ptr != text.data() + 7) {
                    json::fail("'" + field + "' must be \"#rrggbb\" or [r, g, b]", where);
                }
                return {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8),
                        static_cast<std::uint8_t>(rgb)};
            }
            if (!value.is_array() || value.as_array().size() < 3 || value.as_array().size() > 4) {
                json::fail("'" + field + "' must be \"#rrggbb\" or [r, g, b]", where);
            }
            const auto& parts = value.as_array();
            return {colorChannel(parts[0], field, where), colorChannel(parts[1], field, where),
                    colorChannel(parts[2], field, where),
                    parts.size() == 4 ? colorChannel(parts[3], field, where) : std::uint8_t{255}};
        }

        UniformSpec parseUniform(const std::string& name, const json::Value& value, const std::string& where) {
            const std::string field = "uniforms." + name;
            if (value.is_number()) return {name, json::as<float>(value, field, where)};
            if (value.is_string()) return {name, json::as<std::string>(value, field, where)};
            if (value.is_array()) {
                const auto numbers = json::as<std::vector<float>>(value, field, where);
                switch (numbers.size()) {
                    case 2: return {name, sf::Vector2f(numbers[0], numbers[1])};
                    case 3: return {name, sf::Vector3f(numbers[0], numbers[1], numbers[2])};
                    case 4: return {name, sf::Glsl::Vec4(numbers[0], numbers[1], numbers[2], numbers[3])};
                    default: break;
                }
            }
            json::fail("'" + field + "' must be a number, [x, y], [x, y, z], [x, y, z, w] or a texture name",
                       where);
        }

        // a "lua" effect's function, from its "script", the table's default script or the globals
        void resolveLuaEffect(const json::Reader& effect, const EffectScripts& scripts, EffectSpec& spec) {
            if (!scripts.manager) effect.fail("'lua' effects can't be used here");
            spec.script = effect.get<std::string>("script", scripts.defaultScript);
            std::optional<engine::scripting::LuaFunctionRef> function;
            try {
                // runs the script the first time (later tables share it)
                function = scripts.manager->function(spec.script, spec.name);
            } catch (const std::exception& error) {
                effect.fail(error.what());
            }
            // a global may still be defined later (main.lua runs after the defaults load)
            if (!spec.script.empty() && !function->defined()) {
                effect.fail("Lua function '" + spec.name + "' is not defined in " + function->scriptPath());
            }
            spec.function = std::make_shared<const engine::scripting::LuaFunctionRef>(std::move(*function));
        }


    }

    EffectSpec parseEffect(const json::Reader& effect, const EffectScripts& scripts) {
        using Kind = EffectSpec::Kind;
        constexpr std::array<std::pair<std::string_view, Kind>, 9> kinds{{
            {"shader", Kind::Shader}, {"material", Kind::Material}, {"screen", Kind::Screen},
            {"light", Kind::Light}, {"sprite", Kind::Sprite}, {"sound", Kind::Sound}, {"lua", Kind::Lua},
            {"tint", Kind::Tint}, {"blink", Kind::Blink},
        }};
        EffectSpec spec;
        int found = 0;
        for (const auto& [key, kind] : kinds) {
            if (!effect.has(key)) continue;
            ++found;
            spec.kind = kind;
            if (kind == Kind::Light) spec.light = parseLight(effect.child(key));
            else if (kind == Kind::Tint) spec.color = parseColor(effect, key, spec.color);
            else if (kind == Kind::Blink) spec.alpha = std::clamp(effect.required<float>(key), 0.f, 1.f);
            else spec.name = effect.required<std::string>(key);
        }
        if (found != 1) {
            effect.fail("each effect needs exactly one of shader, material, screen, light, sprite, sound, lua, "
                        "tint, blink");
        }
        if (spec.kind == Kind::Lua) resolveLuaEffect(effect, scripts, spec);
        else if (effect.has("script")) effect.fail("'script' only goes with a 'lua' effect");
        spec.duration = effect.nonNegative("duration", spec.kind == Kind::Screen ? 0.5f : 0.25f);
        spec.durationSet = effect.has("duration");
        spec.scale = effect.positive("scale", 1.f);
        spec.glow = std::clamp(effect.nonNegative("glow", spec.glow), 0.f, 4.f);
        spec.rate = effect.positive("rate", spec.rate);
        spec.volume = effect.nonNegative("volume", 1.f);
        spec.stack = effect.get("stack", false);
        spec.follow = effect.get("follow", false);
        if (const auto* uniforms = effect.find("uniforms")) {
            if (!uniforms->is_object()) effect.fail("'uniforms' must be an object");
            for (const auto& entry : uniforms->as_object()) {
                spec.uniforms.push_back(parseUniform(std::string(entry.key()), entry.value(), effect.where()));
            }
        }
        return spec;
    }

    sf::Color parseColor(const json::Reader& object, const std::string_view key, const sf::Color fallback) {
        const auto* value = object.find(key);
        return value ? parseColorValue(*value, std::string(key), object.where()) : fallback;
    }

    engine::components::Light parseLight(const json::Reader& light, engine::components::Light defaults) {
        if (const auto* color = light.find("color")) defaults.color = parseColorValue(*color, "color", light.where());
        defaults.intensity = light.nonNegative("intensity", defaults.intensity);
        defaults.radius = light.nonNegative("radius", defaults.radius);
        defaults.offset = light.get("offset", defaults.offset);
        defaults.flicker = light.nonNegative("flicker", defaults.flicker);
        defaults.fade = light.get("fade", defaults.fade);
        return defaults;
    }

    std::optional<engine::components::Light> optionalLight(const json::Reader& definition) {
        const auto* value = definition.find("light");
        if (!value) return std::nullopt;
        if (value->is_bool()) {
            if (value->as_bool()) definition.fail("'light' must be an object or false");
            return engine::components::Light{.radius = 0.f};
        }
        return parseLight(definition.child("light"));
    }

    std::shared_ptr<const ActionTable> parseActionTable(const json::Reader& actions, const EffectScripts& scripts) {
        auto table = std::make_shared<ActionTable>();
        for (const auto& entry : actions.object()) {
            const std::string name(entry.key());
            const auto& list = entry.value();
            if (name.starts_with("//") || name.starts_with("_")) continue; // comments
            if (!list.is_array()) actions.fail("'" + name + "' must be an array of effects");
            auto& effects = (*table)[name];
            for (const auto& item : list.as_array()) {
                if (!item.is_object()) actions.fail("each effect in '" + name + "' must be an object");
                effects.push_back(
                    parseEffect(json::Reader(item.as_object(), actions.where() + " (" + name + ")"), scripts));
            }
        }
        return table;
    }

    std::shared_ptr<const ActionTable> loadActionTable(const std::filesystem::path& path,
                                                       const EffectScripts& scripts) {
        if (!std::filesystem::exists(path)) {
            engine::logging::warn("no {}; actions have no effects", path.string());
            return std::make_shared<ActionTable>();
        }
        try {
            const auto object = json::readObjectFile(path, "action effects");
            return parseActionTable(json::Reader(object, path.string()), scripts);
        } catch (const std::exception& error) {
            engine::logging::error("{}", error.what());
            return std::make_shared<ActionTable>();
        }
    }
}
