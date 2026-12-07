#ifndef METEORSHIP_NUKLEARUI_H
#define METEORSHIP_NUKLEARUI_H

// Nuklear on the game window, through the SFML + OpenGL 3 backend (nuklear_sfml_gl3.h):
// set up with Nuklear's default font, fed the window's events and drawn once a frame,
// and shut down with the window's context current. The backend keeps its state in one
// global, so there is one of these at a time, and OpenGL's functions must be loaded
// before it is made (graphics::loadOpenGl).

struct nk_context;

namespace sf {
    class Event;
    class RenderWindow;
}

namespace ms::engine::ui {
    class NuklearUi {
        sf::RenderWindow& window;
        nk_context* ctx = nullptr;

    public:
        explicit NuklearUi(sf::RenderWindow& target);
        ~NuklearUi();
        NuklearUi(const NuklearUi&) = delete;
        NuklearUi& operator=(const NuklearUi&) = delete;

        // what screens build their widgets in, between endInput and render
        [[nodiscard]] nk_context* context() const { return ctx; }

        // one frame's input: beginInput, handle for each of the window's events, endInput
        void beginInput();
        void handle(const sf::Event& event);
        void endInput();

        // draws the widgets built this frame
        void render();
    };
}

#endif //METEORSHIP_NUKLEARUI_H
