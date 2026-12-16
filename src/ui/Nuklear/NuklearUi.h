#ifndef METEORSHIP_NUKLEARUI_H
#define METEORSHIP_NUKLEARUI_H

// Nuklear on the game window, through the SFML + OpenGL 3 backend (nuklear_sfml_gl3.h):
// set up with the fonts its owner adds (Nuklear's default one when it adds none), fed the
// window's events and drawn once a frame, and shut down with the window's context current.
// The backend keeps its state in one global, so there is one of these at a time, and
// OpenGL's functions must be loaded before it is made (engine::graphics::loadOpenGl).

#include <functional>

struct nk_context;
struct nk_font_atlas;

namespace sf {
    class Event;
    class RenderWindow;
}

namespace ms::ui::nuklear {
    class NuklearUi {
        sf::RenderWindow& window;
        nk_context* ctx = nullptr;
        bool antiAliasing = true;

    public:
        // addFonts is called once, while the font atlas is being built: whatever it adds
        // (nk_font_atlas_add_*) is baked into the atlas texture; the first font it adds is
        // the default one
        using FontSetup = std::function<void(nk_font_atlas& atlas)>;

        explicit NuklearUi(sf::RenderWindow& target, const FontSetup& addFonts = {});
        ~NuklearUi();
        NuklearUi(const NuklearUi&) = delete;
        NuklearUi& operator=(const NuklearUi&) = delete;

        // what screens build their widgets in, between endInput and render
        [[nodiscard]] nk_context* context() const { return ctx; }

        // off draws shapes with hard edges (pixel art); text is unaffected
        void setAntiAliasing(const bool on) { antiAliasing = on; }

        // one frame's input: beginInput, handle for each of the window's events, endInput
        void beginInput();
        void handle(const sf::Event& event);
        void endInput();

        // the window was made anew (App::applyWindow): its new OpenGL context, current now,
        // gets the vertex array contexts don't share
        void windowRecreated();

        // draws the widgets built this frame
        void render();
        // the same into a target of that size whose framebuffer the caller has bound (a preview
        // drawn offscreen), instead of the window; the window's GL context must be current
        void render(unsigned width, unsigned height);
    };
}

#endif //METEORSHIP_NUKLEARUI_H
