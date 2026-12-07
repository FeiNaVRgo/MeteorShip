#include "engine/Graphics/OpenGl.h"

#include <glad/glad.h>

#include <stdexcept>

#include <SFML/Window/Window.hpp>

namespace ms::engine::graphics {
    OpenGlInfo loadOpenGl(sf::Window& window) {
        (void)window.setActive(true);
        if (!gladLoadGL()) throw std::runtime_error("Failed to load OpenGL functions (gladLoadGL)");
        const auto text = [](const GLenum name) {
            const auto* value = reinterpret_cast<const char*>(glGetString(name));
            return std::string(value ? value : "unknown");
        };
        return {.renderer = text(GL_RENDERER), .vendor = text(GL_VENDOR), .version = text(GL_VERSION)};
    }
}
