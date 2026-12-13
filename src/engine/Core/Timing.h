#ifndef METEORSHIP_TIMING_H
#define METEORSHIP_TIMING_H

// Time-keeping helpers shared by the scenes and the systems.

#include <algorithm>
#include <chrono>
#include <concepts>
#include <functional>
#include <type_traits>
#include <utility>

namespace ms::engine::utility {
    // The game simulates in fixed steps of this many seconds (60 a second). Rules that
    // count steps, such as Noita's "every frame", count these.
    inline constexpr float SimulationStep = 1.f / 60.f;

    // Runs f and returns how long it took, in seconds (for the F1 overlay).
    template<std::invocable F>
    [[nodiscard]] float measureSeconds(F&& f) {
        const auto start = std::chrono::steady_clock::now();
        std::invoke(std::forward<F>(f));
        return std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    }

    // A fixed simulation step: frames bank their time, and every whole step in the
    // bank runs once. Step and the frame-time cap are template arguments, so a
    // different simulation rate is a different type, not a runtime setting.
    //   FixedTimestep<1.f / 60.f> clock;
    //   clock.run(frameTime, [&](float dt) { simulate(dt); return keepGoing; });
    //
    // The cap is what a frame may make up: 0.1 s is 6 steps of 1/60. When steps cost
    // more than they cover (a busy fight in a debug build), every frame runs the most
    // steps it may and the game runs slower than real time; a small cap keeps those
    // frames short. With 0.25 s (15 steps) such a fight dropped to 4 fps.
    template<float Step, float MaxFrameTime = 0.1f>
        requires(Step > 0.f && MaxFrameTime >= Step)
    class FixedTimestep {
        float accumulator = 0.f;

    public:
        static constexpr float step = Step;

        // Banks elapsedTime (capped, so a hitch doesn't cause a spiral of catch-up steps)
        // and calls step(Step) for every whole step. A step returning false drops the
        // rest of the bank; a void step always continues.
        template<typename F>
            requires std::invocable<F&, float>
        void run(const float elapsedTime, F&& stepFunction) {
            accumulator += std::min(elapsedTime, MaxFrameTime);
            while (accumulator >= Step) {
                accumulator -= Step;
                if constexpr (std::same_as<std::invoke_result_t<F&, float>, bool>) {
                    if (!std::invoke(stepFunction, Step)) {
                        accumulator = 0.f;
                        return;
                    }
                } else {
                    std::invoke(stepFunction, Step);
                }
            }
        }

        // forget the banked time (after a pause, so it isn't made up in a burst)
        void reset() { accumulator = 0.f; }
    };
}

#endif //METEORSHIP_TIMING_H
