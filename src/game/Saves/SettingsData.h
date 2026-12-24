//
// Created by iformat on 11/27/26.
//

#ifndef METEORSHIP_SETTINGSDATA_H
#define METEORSHIP_SETTINGSDATA_H

#include <cstdint>
#include <map>
#include <string>

#include "engine/App/WindowSettings.h"

namespace ms::saves {
    struct SettingsData
    {
        // the window's size and fullscreen, which the engine's App opens and remembers
        engine::app::WindowSettings window;

        struct Audio {
            double master_volume = 0.8;
            // no sound while the game window isn't in front
            bool mute_unfocused = false;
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
            // added to the look's brightness (look.json "grade"): below 0 darker
            double brightness = 0.0;
            // times the look's saturation: 0 = grey, 1 = as the look has it
            double saturation = 1.0;
            // which GPU draws, read at start (engine/Graphics/GpuChoice.h): "fastest", or the
            // PCI address of one picked on Settings -> DRAWING ("0000:01:00.0")
            std::string gpu = "fastest";
        } graphics;

        struct Gameplay {
            // 0: a new random seed every run. Anything else: every run uses this seed,
            // so a run logged as "Run seed N" in game.log can be played again
            std::uint64_t seed = 0;
            // a run pauses when the game window goes to the background
            bool pause_unfocused = false;
            // bars over damaged enemies
            bool health_bars = true;
            // arrows at the window's edge pointing at enemies off screen
            bool offscreen_markers = true;
        } gameplay;

        // the minimap and the map screen (scripts/lua/ui/parts/map_parts.lua draws both;
        // map_options.lua, next to it, has a row for each of these)
        struct Map {
            // ---- the minimap in the HUD ----
            bool minimap = true;
            // which corner of the window it keeps to, and how far from it (px): "top_left",
            // "top_right", "bottom_left" or "bottom_right"
            std::string corner = "bottom_right";
            int offset_x = 16;
            int offset_y = 24;
            int size = 220;               // px across
            std::string shape = "square"; // or "round"
            int zoom = 4;                 // 1, the furthest out, to 8
            bool turn = false;            // turned with the ship, its nose up; else north is up
            double opacity = 0.8;         // what is behind the marks: 0 = see-through
            bool compass = true;          // N, E, S and W on its edge
            bool readout = true;          // the ship's place and the map's key under it

            // ---- what both show ----
            std::string theme = "holo";   // a set of colours (map_parts.lua lists them)
            double mark_size = 1.0;       // times the usual
            bool grid = true;             // lines between the chunks
            bool regions = true;          // the ground under a structure in its colour
            bool enemies = true;
            bool rocks = true;
            bool loot = true;             // scrap and items
            bool pull = true;             // how far black holes reach
            bool landmarks = true;        // the structures found so far, and the start
            bool names = true;            // next to landmarks and waypoints, on the map screen
            bool waypoints = true;

            // ---- waypoints in space, over the run ----
            bool beacons = true;          // markers on them, or at the window's edge towards them
            bool distances = true;        // how far, next to each

            // the run stands still while the map screen is open
            bool pause = true;
        } map;

        struct Display {
            // the frame rate in the corner, over every scene
            bool show_fps = true;
        } display;

        // the player's controls: an action's id -> its key or mouse button ("thrust": "W",
        // "fire": "MouseLeft"); game/Ship/Controls.h lists the actions and their defaults
        std::map<std::string, std::string> controls;

        std::string language = "en";
    };
}
#endif //METEORSHIP_SETTINGSDATA_H
