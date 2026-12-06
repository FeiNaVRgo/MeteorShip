//
// Created by iformat on 11/27/26.
//

#ifndef METEORSHIP_SETTINGSDATA_H
#define METEORSHIP_SETTINGSDATA_H

#include <cstdint>
#include <string>

namespace ms::engine::utility {
    struct SettingsData
    {
        struct Window {
            int  width      = 1280;
            int  height     = 720;
            bool fullscreen = false; // read when the window is made, so it applies on the next start
        } window;

        struct Audio {
            double master_volume = 0.8;
        } audio;

        struct Collision {
            // "auto" (first OpenCL GPU), "cpu", or a GPU name as the Settings screen lists it
            std::string backend = "auto";
            // smaller batches of triangle pairs stay on the CPU; 0 sends everything to the GPU
            int gpu_min_pairs = 4096;
        } collision;

        struct Graphics {
            bool bloom = true;
            // 0 = no glow; 1 = the tuned default; above 1 = stronger
            double bloom_intensity = 1.0;
            // how much the screen corners darken, 0 = off
            double vignette = 0.25;
            // point lights (shots, explosions, the ship); off = everything evenly lit
            bool lighting = true;
            // brightness where no light reaches: 1 = as bright as unlit, lower = moodier
            double ambient = 0.9;
            // sprites shaded by the direction light comes from (their normal maps)
            bool normal_maps = true;
            // 0 = flat, 1 = as authored, 2 = exaggerated
            double normal_strength = 1.0;
            // shockwaves, chromatic flashes and other full-screen effects from actions
            bool screen_effects = true;
            // which GPU draws, read at start (engine/Graphics/GpuChoice.h): "fastest" draws
            // on a laptop's discrete GPU, "system" on whichever the system starts it on
            std::string gpu = "fastest";
        } graphics;

        struct Gameplay {
            // 0: a new random seed every run. Anything else: every run uses this seed,
            // so a run logged as "Run seed N" in game.log can be played again
            std::uint64_t seed = 0;
        } gameplay;

        std::string language = "en";
    };
}
#endif //METEORSHIP_SETTINGSDATA_H
