#ifndef METEORSHIP_WINDOWSETTINGS_H
#define METEORSHIP_WINDOWSETTINGS_H

namespace ms::engine::app {
    // The window as the player left it, kept in a game's settings (App remembers a resize).
    // App::applyWindow() shows a change at once.
    struct WindowSettings {
        // the windowed size; fullscreen always fills the desktop
        int width = 1280;
        int height = 720;
        bool fullscreen = false;
        // fullscreen as a window without borders over the desktop, which switches away
        // without the screen changing mode
        bool borderless = false;
        // frames wait for the screen's refresh: no tearing, at most the screen's rate
        bool vsync = false;
        // the most frames a second, 0 for no limit; not used while vsync is on
        int frame_limit = 0;
    };
}

#endif //METEORSHIP_WINDOWSETTINGS_H
