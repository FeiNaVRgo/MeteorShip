#ifndef METEORSHIP_GRAVITYLENSDRAWING_H
#define METEORSHIP_GRAVITYLENSDRAWING_H

// Gravity lenses (components::GravityLens), such as a black hole's. Before anything else
// is drawn, the scene (only the starfield then) is copied, and a square around each lens
// in view is drawn back over it through the lens shader (gravitational_lens.frag), which
// reads the copy bent towards the well. So the stars behind it are bent and the ships
// flying past aren't. Its picture is an ordinary Drawable with background = true.

namespace ms::engine {
    class World;
}

namespace ms::systems {
    // Bends the stars behind every gravity lens in view. Call after the starfield and
    // before any entity is drawn: it works on what the scene holds so far.
    void drawGravityLenses(engine::World& world);
}

#endif //METEORSHIP_GRAVITYLENSDRAWING_H
