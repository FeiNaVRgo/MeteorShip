#ifndef METEORSHIP_SHADER_UNIFORMS_H
#define METEORSHIP_SHADER_UNIFORMS_H

// A compiled shader's uniforms: which it really uses, where they are, what type they
// are and what they hold now, so values are set cheaply and only when they change.
//
// sf::Shader::setUniform looks the name up and makes four OpenGL calls for every value
// (remember the current program, switch to this one, set the value, switch back), every
// frame, even when nothing changed; it also prints "Uniform ... not found in shader" for
// a name the shader doesn't use or that the compiler optimised away. A UniformTable asks
// OpenGL once, after linking, for the active uniforms and their starting values, and then:
//   - sets a value with one call straight into the program (glProgramUniform*, OpenGL
//     4.1), or switching programs itself where that call doesn't exist;
//   - skips a value the program already holds;
//   - ignores names the shader doesn't use, and values of the wrong type (warned once).
// Textures still go through SFML, which binds them when the shader is drawn with.
//
// One program serves every effect that uses its shader, and a uniform keeps its value
// until it is set again. So a value one effect gives (an enemy's hit flash at 0.6) would
// stay for the next effect that doesn't give it (the player's, which should get the
// shader's 0.85). Values set as `own` are an effect's own; restoreDefaults puts them back
// to the shader's defaults (its GLSL initialisers) before the next effect is applied.
// See ShaderEffect::apply.

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <SFML/Graphics/Glsl.hpp>
#include <SFML/Graphics/Shader.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>

#include "engine/Utility/StringMap.h"

namespace ms::engine::graphics {
    class UniformTable {
    public:
        // The shader's active uniforms and their values, or nullopt when OpenGL can't say
        // (no GL functions, or an answer that can't be right). Needs the GL context the
        // shader was made in to be active, as loading it does.
        [[nodiscard]] static std::optional<UniformTable> read(const sf::Shader& shader);
        // A table that can't say what the shader uses: everything is set, through SFML.
        [[nodiscard]] static UniformTable unknown();
        // Tables with no program behind them, which never call OpenGL (the unit tests):
        // names only, or floats with their defaults.
        [[nodiscard]] static UniformTable ofNames(std::initializer_list<std::string_view> names);
        [[nodiscard]] static UniformTable ofFloats(std::initializer_list<std::pair<std::string_view, float>> defaults);

        // true when the shader is known to use `name` (an array without its "[0]")
        [[nodiscard]] bool knows(std::string_view name) const;
        // false only when the shader is known not to use `name`
        [[nodiscard]] bool mayUse(std::string_view name) const { return !known || knows(name); }

        // Sets `name` on `shader` (the shader this table was read from) when the shader uses
        // it and doesn't hold that value already. own: the value is an effect's own (see
        // restoreDefaults); engine values (time, an entity's health...) are not.
        void set(sf::Shader& shader, std::string_view name, float value, bool own = false);
        void set(sf::Shader& shader, std::string_view name, sf::Vector2f value, bool own = false);
        void set(sf::Shader& shader, std::string_view name, sf::Vector3f value, bool own = false);
        void set(sf::Shader& shader, std::string_view name, const sf::Glsl::Vec4& value, bool own = false);
        void set(sf::Shader& shader, std::string_view name, int value, bool own = false);
        void set(sf::Shader& shader, std::string_view name, const sf::Texture& texture, bool own = false);
        void set(sf::Shader& shader, std::string_view name, sf::Shader::CurrentTextureType, bool own = false);

        // Puts every value an effect set as its own back to the shader's default, except
        // those keeps(name) claims (the next effect's own).
        template<typename Keeps>
        void restoreDefaults(sf::Shader& shader, Keeps&& keeps) {
            if (owned == 0) return;
            for (Slot& slot : slots) {
                if (slot.own && !keeps(std::string_view(slot.name))) restore(shader, slot);
            }
        }

        // the float `name` holds as far as the table knows (nullopt: not a float it keeps)
        [[nodiscard]] std::optional<float> held(std::string_view name) const;
        // values sent (OpenGL calls) and skipped because the program held them already
        [[nodiscard]] std::size_t calls() const { return sent; }
        [[nodiscard]] std::size_t skips() const { return skipped; }

    private:
        // a value as the program holds it: up to 4 floats or ints, bit for bit
        using Data = std::array<std::uint32_t, 4>;
        // Float and Int: set and remembered here. Other (samplers, matrices, arrays):
        // through SFML every time.
        enum class Kind : std::uint8_t { Float, Int, Other };

        struct Slot {
            std::string name;
            int location = -1;
            Kind kind = Kind::Other;
            int components = 1; // 1..4
            Data defaults{};    // as linked: the GLSL initialiser, or zero
            Data current{};     // what the program holds now
            bool own = false;   // current is an effect's own value
        };

        std::vector<Slot> slots;
        utility::StringMap<std::size_t> index;
        unsigned program = 0;
        bool known = true;      // false: unknown(), everything goes through SFML
        std::size_t owned = 0;  // slots holding an effect's own value
        std::size_t sent = 0;
        std::size_t skipped = 0;

        [[nodiscard]] Slot* find(std::string_view name);
        // `data` (kind, components) into slot; false when the slot's type doesn't take it
        bool put(Slot& slot, Kind kind, int components, const Data& data, bool own);
        void write(const Slot& slot, const Data& data);
        void restore(sf::Shader& shader, Slot& slot);
        void markOwn(Slot& slot, bool own);
        // a value set through SFML: Other slots, unknown tables, mismatched types
        template<typename T>
        void viaSfml(sf::Shader& shader, std::string_view name, const T& value);
        template<typename T>
        void setValue(sf::Shader& shader, std::string_view name, const T& value, Kind kind, int components,
                      const Data& data, bool own);
    };

    // `name` on `shader`, through its table when it has one, else through SFML
    template<typename T>
    void setUniform(sf::Shader& shader, UniformTable* table, const std::string_view name, const T& value) {
        if (table) table->set(shader, name, value);
        else shader.setUniform(std::string(name), value);
    }
}

#endif //METEORSHIP_SHADER_UNIFORMS_H
