#ifndef METEORSHIP_WINDOWSETTINGS_H
#define METEORSHIP_WINDOWSETTINGS_H

namespace ms::engine::app {
    // The window as the player left it, kept in a game's settings (App remembers a resize).
    struct WindowSettings {
        int width = 1280;
        int height = 720;
        bool fullscreen = false; // read when the window is made, so it applies on the next start
    };
}

#endif //METEORSHIP_WINDOWSETTINGS_H
