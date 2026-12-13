#ifndef METEORSHIP_UI_EDITOR_IMGUISFML_H
#define METEORSHIP_UI_EDITOR_IMGUISFML_H

// Dear ImGui on an SFML window: the window's events in (mouse, keys, text, focus), its
// OpenGL 3 renderer (imgui_impl_opengl3) out. The UI editor's own panels use it; the
// preview inside them is drawn by the game's UI code.

namespace sf {
    class Event;
    class RenderWindow;
}

namespace ms::ui_editor::imgui_sfml {
    // makes ImGui's context for the window (its GL context current)
    void init(sf::RenderWindow& window);
    void shutdown();
    // every event of the window
    void handle(const sf::Event& event);
    // before building this frame's panels
    void newFrame(sf::RenderWindow& window, float seconds);
    // after them: draws them into the window
    void render();
}

#endif //METEORSHIP_UI_EDITOR_IMGUISFML_H
