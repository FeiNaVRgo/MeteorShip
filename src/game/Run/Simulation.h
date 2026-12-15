#ifndef METEORSHIP_SIMULATION_H
#define METEORSHIP_SIMULATION_H

namespace ms::run {
    // MeteorShip simulates in fixed steps of this many seconds (60 a second): the main
    // scene's clock (engine::core::FixedTimestep) runs at it, and rules that count steps,
    // such as Noita's "every frame", count these.
    inline constexpr float SimulationStep = 1.f / 60.f;
}

#endif //METEORSHIP_SIMULATION_H
