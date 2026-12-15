#include <exception>

#include "game/Game.h"
#include "engine/Platform/Steam.h"
#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>

// A laptop's graphics drivers draw a program on its discrete GPU when the program
// exports these (NVIDIA Optimus, AMD PowerXpress). Linux has nothing like them; there the
// game picks the GPU itself before opening its window (engine/Graphics/GpuChoice.h).
extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 1;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main()
{
    // before anything loads a file, so no path depends on the working directory
    ms::engine::files::initDataRoot();
    // a release build started without Steam: Steam starts it again, this one leaves
    auto steam = ms::appInfo().steam;
    steam.folder = ms::engine::files::executableFolder();
    if (ms::engine::platform::Steam::restartThroughSteam(steam)) return 0;
    try {
        ms::Game game;
        game.run();
    } catch (const std::exception& error) {
        // startup failures (no OpenGL, missing assets...) end up here
        ms::engine::log::error("Fatal: {}", error.what());
#if defined(_WIN32)
        MessageBoxA(nullptr, error.what(), "MeteorShip failed to start", MB_OK | MB_ICONERROR);
#endif
        return 1;
    }
    return 0;
}
