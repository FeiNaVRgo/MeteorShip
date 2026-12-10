#include "engine/Graphics/ShaderUniforms.h"

#include <algorithm>
#include <cstring>

#include <glad/glad.h>

#include "engine/Utility/Log.h"

namespace ms::engine::graphics {
    namespace {
        // glProgramUniform* sets a value without making the program current (OpenGL 4.1)
        bool direct() {
            static const bool available = GLAD_GL_VERSION_4_1 && glProgramUniform1fv && glProgramUniform2fv &&
                                          glProgramUniform3fv && glProgramUniform4fv && glProgramUniform1iv &&
                                          glProgramUniform2iv && glProgramUniform3iv && glProgramUniform4iv;
            return available;
        }

        template<typename T, std::size_t N>
        std::array<std::uint32_t, 4> pack(const T (&values)[N]) {
            static_assert(sizeof(T) == sizeof(std::uint32_t) && N <= 4);
            std::array<std::uint32_t, 4> data{};
            std::memcpy(data.data(), values, sizeof(values));
            return data;
        }

        const char* typeName(const bool isFloat, const int components) {
            constexpr const char* floats[] = {"float", "vec2", "vec3", "vec4"};
            constexpr const char* ints[] = {"int", "ivec2", "ivec3", "ivec4"};
            const int at = std::clamp(components, 1, 4) - 1;
            return isFloat ? floats[at] : ints[at];
        }
    }

    std::optional<UniformTable> UniformTable::read(const sf::Shader& shader) {
        const auto program = static_cast<GLuint>(shader.getNativeHandle());
        // glad isn't loaded (the unit tests), or there is no program
        if (program == 0 || !glGetProgramiv || !glGetActiveUniform || !glGetUniformLocation || !glGetUniformfv ||
            !glGetUniformiv || !glGetError) {
            return std::nullopt;
        }
        while (glGetError() != GL_NO_ERROR) {} // clear what came before

        GLint count = 0;
        GLint longest = 0;
        glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &count);
        glGetProgramiv(program, GL_ACTIVE_UNIFORM_MAX_LENGTH, &longest);
        if (glGetError() != GL_NO_ERROR || count <= 0) return std::nullopt;

        UniformTable table;
        table.program = program;
        std::vector<GLchar> buffer(static_cast<std::size_t>(std::max(longest, 1)));
        for (GLint at = 0; at < count; ++at) {
            GLsizei length = 0;
            GLint size = 0;
            GLenum type = 0;
            glGetActiveUniform(program, static_cast<GLuint>(at), static_cast<GLsizei>(buffer.size()), &length, &size,
                               &type, buffer.data());
            Slot slot;
            slot.name.assign(buffer.data(), static_cast<std::size_t>(std::max(length, 0)));
            if (slot.name.ends_with("[0]")) slot.name.resize(slot.name.size() - 3);
            if (slot.name.empty() || slot.name.starts_with("gl_") || table.index.contains(slot.name)) continue;
            slot.location = glGetUniformLocation(program, slot.name.c_str());

            switch (type) {
                case GL_FLOAT: slot.kind = Kind::Float; slot.components = 1; break;
                case GL_FLOAT_VEC2: slot.kind = Kind::Float; slot.components = 2; break;
                case GL_FLOAT_VEC3: slot.kind = Kind::Float; slot.components = 3; break;
                case GL_FLOAT_VEC4: slot.kind = Kind::Float; slot.components = 4; break;
                case GL_INT: case GL_BOOL: slot.kind = Kind::Int; slot.components = 1; break;
                case GL_INT_VEC2: case GL_BOOL_VEC2: slot.kind = Kind::Int; slot.components = 2; break;
                case GL_INT_VEC3: case GL_BOOL_VEC3: slot.kind = Kind::Int; slot.components = 3; break;
                case GL_INT_VEC4: case GL_BOOL_VEC4: slot.kind = Kind::Int; slot.components = 4; break;
                default: slot.kind = Kind::Other; break; // samplers, matrices, unsigned...
            }
            if (size != 1 || slot.location < 0) slot.kind = Kind::Other; // arrays: SFML sets their first element

            if (slot.kind == Kind::Float) {
                GLfloat values[16]{};
                glGetUniformfv(program, slot.location, values);
                std::memcpy(slot.defaults.data(), values, sizeof(GLfloat) * static_cast<std::size_t>(slot.components));
            } else if (slot.kind == Kind::Int) {
                GLint values[16]{};
                glGetUniformiv(program, slot.location, values);
                std::memcpy(slot.defaults.data(), values, sizeof(GLint) * static_cast<std::size_t>(slot.components));
            }
            slot.current = slot.defaults;
            table.index.emplace(slot.name, table.slots.size());
            table.slots.push_back(std::move(slot));
        }
        if (glGetError() != GL_NO_ERROR || table.slots.empty()) return std::nullopt;
        return table;
    }

    UniformTable UniformTable::unknown() {
        UniformTable table;
        table.known = false;
        return table;
    }

    UniformTable UniformTable::ofNames(const std::initializer_list<std::string_view> names) {
        UniformTable table;
        for (const auto name : names) {
            Slot slot;
            slot.name = std::string(name);
            table.index.emplace(slot.name, table.slots.size());
            table.slots.push_back(std::move(slot));
        }
        return table;
    }

    UniformTable UniformTable::ofFloats(const std::initializer_list<std::pair<std::string_view, float>> defaults) {
        UniformTable table;
        for (const auto& [name, value] : defaults) {
            Slot slot;
            slot.name = std::string(name);
            slot.kind = Kind::Float;
            const float values[1] = {value};
            slot.defaults = slot.current = pack(values);
            table.index.emplace(slot.name, table.slots.size());
            table.slots.push_back(std::move(slot));
        }
        return table;
    }

    std::optional<float> UniformTable::held(const std::string_view name) const {
        const auto found = index.find(name);
        if (found == index.end()) return std::nullopt;
        const Slot& slot = slots[found->second];
        if (slot.kind != Kind::Float || slot.components != 1) return std::nullopt;
        float value = 0.f;
        std::memcpy(&value, slot.current.data(), sizeof(value));
        return value;
    }

    bool UniformTable::knows(const std::string_view name) const {
        return known && index.contains(name);
    }

    UniformTable::Slot* UniformTable::find(const std::string_view name) {
        const auto found = index.find(name);
        return found == index.end() ? nullptr : &slots[found->second];
    }

    void UniformTable::markOwn(Slot& slot, const bool own) {
        if (slot.own == own) return;
        slot.own = own;
        if (own) ++owned;
        else --owned;
    }

    void UniformTable::write(const Slot& slot, const Data& data) {
        ++sent;
        if (program == 0) return; // a table for the tests
        const auto location = static_cast<GLint>(slot.location);
        GLfloat floats[4];
        GLint ints[4];
        std::memcpy(floats, data.data(), sizeof(floats));
        std::memcpy(ints, data.data(), sizeof(ints));
        const bool isFloat = slot.kind == Kind::Float;
        if (direct()) {
            switch (slot.components) {
                case 1: isFloat ? glProgramUniform1fv(program, location, 1, floats) : glProgramUniform1iv(program, location, 1, ints); break;
                case 2: isFloat ? glProgramUniform2fv(program, location, 1, floats) : glProgramUniform2iv(program, location, 1, ints); break;
                case 3: isFloat ? glProgramUniform3fv(program, location, 1, floats) : glProgramUniform3iv(program, location, 1, ints); break;
                default: isFloat ? glProgramUniform4fv(program, location, 1, floats) : glProgramUniform4iv(program, location, 1, ints); break;
            }
            return;
        }
        // older OpenGL: make the program current for the call, as SFML does
        GLint previous = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &previous);
        if (static_cast<GLuint>(previous) != program) glUseProgram(program);
        switch (slot.components) {
            case 1: isFloat ? glUniform1fv(location, 1, floats) : glUniform1iv(location, 1, ints); break;
            case 2: isFloat ? glUniform2fv(location, 1, floats) : glUniform2iv(location, 1, ints); break;
            case 3: isFloat ? glUniform3fv(location, 1, floats) : glUniform3iv(location, 1, ints); break;
            default: isFloat ? glUniform4fv(location, 1, floats) : glUniform4iv(location, 1, ints); break;
        }
        if (static_cast<GLuint>(previous) != program) glUseProgram(static_cast<GLuint>(previous));
    }

    bool UniformTable::put(Slot& slot, const Kind kind, const int components, const Data& data, const bool own) {
        if (slot.kind != kind || slot.components != components) {
            logging::writeOnce<logging::Level::Warn>("uniform type " + slot.name + typeName(kind == Kind::Float, components),
                                                     "Shader uniform '{}' is a {} but was given a {}; the value is ignored",
                                                     slot.name, typeName(slot.kind == Kind::Float, slot.components),
                                                     typeName(kind == Kind::Float, components));
            return false;
        }
        if (slot.current == data) {
            ++skipped;
        } else {
            write(slot, data);
            slot.current = data;
        }
        markOwn(slot, own);
        return true;
    }

    void UniformTable::restore(sf::Shader&, Slot& slot) {
        if (slot.current != slot.defaults) {
            write(slot, slot.defaults);
            slot.current = slot.defaults;
        }
        markOwn(slot, false);
    }

    template<typename T>
    void UniformTable::viaSfml(sf::Shader& shader, const std::string_view name, const T& value) {
        ++sent;
        shader.setUniform(std::string(name), value);
    }

    template<typename T>
    void UniformTable::setValue(sf::Shader& shader, const std::string_view name, const T& value, const Kind kind,
                                const int components, const Data& data, const bool own) {
        if (!known) {
            viaSfml(shader, name, value);
            return;
        }
        Slot* slot = find(name);
        if (!slot) return; // the shader doesn't use it
        if (slot->kind == Kind::Other) {
            viaSfml(shader, name, value);
            return;
        }
        (void)put(*slot, kind, components, data, own);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name, const float value, const bool own) {
        const float values[1] = {value};
        setValue(shader, name, value, Kind::Float, 1, pack(values), own);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name, const sf::Vector2f value, const bool own) {
        const float values[2] = {value.x, value.y};
        setValue(shader, name, value, Kind::Float, 2, pack(values), own);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name, const sf::Vector3f value, const bool own) {
        const float values[3] = {value.x, value.y, value.z};
        setValue(shader, name, value, Kind::Float, 3, pack(values), own);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name, const sf::Glsl::Vec4& value,
                           const bool own) {
        const float values[4] = {value.x, value.y, value.z, value.w};
        setValue(shader, name, value, Kind::Float, 4, pack(values), own);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name, const int value, const bool own) {
        const int values[1] = {value};
        setValue(shader, name, value, Kind::Int, 1, pack(values), own);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name, const sf::Texture& texture, bool) {
        // SFML binds it to a texture unit whenever the shader is drawn with
        if (mayUse(name)) shader.setUniform(std::string(name), texture);
    }

    void UniformTable::set(sf::Shader& shader, const std::string_view name,
                           const sf::Shader::CurrentTextureType current, bool) {
        if (mayUse(name)) shader.setUniform(std::string(name), current);
    }
}
