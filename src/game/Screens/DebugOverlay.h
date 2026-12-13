#ifndef METEORSHIP_DEBUGOVERLAY_H
#define METEORSHIP_DEBUGOVERLAY_H

// The F1 overlay of the main scene: smoothed frame and system timings, what systems
// report on themselves, counts read from the world, a tag on every chunk on screen and
// the chunk map. This gathers them into the debug view's model (assets/screens/debug.xml,
// scripts/lua/ui/debug.lua shows them; UI_SCREENS.md lists them).

#include <string_view>
#include <vector>

#include <sol/forward.hpp>

#include "engine/Utility/Math.h"

namespace sf {
    class RenderWindow;
}

namespace ms::engine {
    class World;
}

namespace ms::screens {
    class Ui;

    class DebugOverlay {
        // smoothed, in seconds
        engine::utility::RunningAverage<float> frameTime, stepTime;
        // every system's, in the order they were registered
        std::vector<std::string_view> systemNames;
        std::vector<engine::utility::RunningAverage<float>> systemTimes;

    public:
        void addFrame(const float seconds) { frameTime.add(seconds); }
        // after a simulation step of the world's ECS, which timed each system
        void addStep(engine::World& world);

        // the numbers, the chunk tags and the chunk map into the debug view's model
        void write(const sol::table& model, engine::World& world, const sf::RenderWindow& window) const;
    };
}

#endif //METEORSHIP_DEBUGOVERLAY_H
