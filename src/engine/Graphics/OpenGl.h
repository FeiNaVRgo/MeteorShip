#ifndef METEORSHIP_OPENGL_H
#define METEORSHIP_OPENGL_H

// OpenGL's functions, loaded once the window has made its context, and what the driver
// says it draws on. Nuklear's backend and the shader uniform lookups call OpenGL
// directly, so this runs before either.

#include <string>

namespace sf {
    class Window;
}

namespace ms::engine::graphics {
    // as the driver names things (glGetString); "unknown" where it says nothing
    struct OpenGlInfo {
        std::string renderer; // GL_RENDERER, the GPU: "NVIDIA GeForce RTX 3060 Laptop GPU/PCIe/SSE2"
        std::string vendor;   // GL_VENDOR
        std::string version;  // GL_VERSION
    };

    // Makes `window`'s context current and loads OpenGL's functions (glad) for it;
    // throws std::runtime_error when they can't be loaded.
    [[nodiscard]] OpenGlInfo loadOpenGl(sf::Window& window);
}

#endif //METEORSHIP_OPENGL_H
