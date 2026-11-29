//
// Created by iformat on 11/27/26.
//

#ifndef METEORSHIP_SETTINGSDATA_H
#define METEORSHIP_SETTINGSDATA_H

#include <string>

namespace ms::utility {
    struct SettingsData
    {
        struct Window {
            int  width      = 1280;
            int  height     = 720;
            bool fullscreen = false;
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

        std::string language = "en";
    };
}
#endif //METEORSHIP_SETTINGSDATA_H
