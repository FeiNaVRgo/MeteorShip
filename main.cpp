#include <exception>

#include "game/Game.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#endif

int main()
{
    // before anything loads a file, so no path depends on the working directory
    ms::engine::utility::initDataRoot();
    try {
        ms::Game game;
        game.run();
    } catch (const std::exception& error) {
        // startup failures (no OpenGL, missing assets...) end up here
        ms::engine::logging::error("Fatal: {}", error.what());
#if defined(_WIN32)
        MessageBoxA(nullptr, error.what(), "MeteorShip failed to start", MB_OK | MB_ICONERROR);
#endif
        return 1;
    }
    return 0;
}
