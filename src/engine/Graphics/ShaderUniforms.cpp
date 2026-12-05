#include "engine/Graphics/ShaderUniforms.h"

#include <algorithm>
#include <vector>

#include <glad/glad.h>

namespace ms::engine::graphics {
    std::optional<UniformNames> activeUniforms(const sf::Shader& shader) {
        const auto program = static_cast<GLuint>(shader.getNativeHandle());
        // glad isn't loaded (the unit tests), or there is no program
        if (program == 0 || !glGetProgramiv || !glGetActiveUniform || !glGetError) return std::nullopt;
        while (glGetError() != GL_NO_ERROR) {} // clear what came before

        GLint count = 0;
        GLint longest = 0;
        glGetProgramiv(program, GL_ACTIVE_UNIFORMS, &count);
        glGetProgramiv(program, GL_ACTIVE_UNIFORM_MAX_LENGTH, &longest);
        if (glGetError() != GL_NO_ERROR || count <= 0) return std::nullopt;

        std::vector<GLchar> buffer(static_cast<std::size_t>(std::max(longest, 1)));
        UniformNames names;
        for (GLint index = 0; index < count; ++index) {
            GLsizei length = 0;
            GLint size = 0;
            GLenum type = 0;
            glGetActiveUniform(program, static_cast<GLuint>(index), static_cast<GLsizei>(buffer.size()), &length,
                               &size, &type, buffer.data());
            std::string name(buffer.data(), static_cast<std::size_t>(std::max(length, 0)));
            if (name.ends_with("[0]")) name.resize(name.size() - 3);
            if (!name.empty()) names.insert(std::move(name));
        }
        if (glGetError() != GL_NO_ERROR || names.empty()) return std::nullopt;
        return names;
    }
}
