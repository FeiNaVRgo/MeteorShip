#include "ui/Nuklear/NuklearUi.h"

#include "ui/Nuklear/nuklear_config.h"

// the one translation unit that compiles the backend's implementation
#define NK_SFML_GL3_IMPLEMENTATION
#include "ui/Nuklear/nuklear_sfml_gl3.h"

#include <SFML/Graphics/RenderWindow.hpp>

namespace ms::ui {
    namespace {
        // Nuklear's vertex and index buffers for one frame of UI
        // (the map screen can have thousands of boxes; the indices are 16 bits, so more than
        // 65,536 vertices of 20 bytes would never be drawn)
        constexpr int maxVertexBuffer = 1024 * 1024;
        constexpr int maxElementBuffer = 256 * 1024;
    }

    nuklear::NuklearUi::NuklearUi(sf::RenderWindow& target, const FontSetup& addFonts) : window(target) {
        (void)window.setActive(true);
        ctx = nk_sfml_init(&window);
        // whatever addFonts adds is baked between the two; with nothing added, Nuklear
        // bakes its default font
        nk_font_atlas* atlas = nullptr;
        nk_sfml_font_stash_begin(&atlas);
        if (addFonts) addFonts(*atlas);
        nk_sfml_font_stash_end();
    }

    nuklear::NuklearUi::~NuklearUi() {
        // its shader, buffers and font texture live in the window's context
        (void)window.setActive(true);
        nk_sfml_shutdown();
    }

    void nuklear::NuklearUi::beginInput() { nk_input_begin(ctx); }

    void nuklear::NuklearUi::handle(const sf::Event& event) {
        // the backend takes a non-const pointer but only reads the event
        nk_sfml_handle_event(const_cast<sf::Event*>(&event));
    }

    void nuklear::NuklearUi::endInput() { nk_input_end(ctx); }

    void nuklear::NuklearUi::windowRecreated() {
        (void)window.setActive(true);
        nk_sfml_device_new_context();
        window.resetGLStates();
    }

    void nuklear::NuklearUi::render() {
        // Nuklear draws with its own GL3 shader, VAO and buffers. push/popGLStates
        // can't save those (they only cover the old attribute stack), so instead we
        // let Nuklear draw and then tell SFML to re-apply all of its own GL state.
        nk_sfml_render(antiAliasing ? NK_ANTI_ALIASING_ON : NK_ANTI_ALIASING_OFF, maxVertexBuffer, maxElementBuffer);
        window.resetGLStates();
    }

    void nuklear::NuklearUi::render(const unsigned width, const unsigned height) {
        nk_sfml_render_size(antiAliasing ? NK_ANTI_ALIASING_ON : NK_ANTI_ALIASING_OFF, maxVertexBuffer, maxElementBuffer,
                            static_cast<int>(width), static_cast<int>(height));
        window.resetGLStates();
    }
}
