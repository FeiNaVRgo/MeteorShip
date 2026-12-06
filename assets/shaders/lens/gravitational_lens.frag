#version 120
// A gravity lens (a gravity_lens component, as black holes have; GravityLensDrawing.h).
// The game draws it over a square around the hole after the starfield and before
// anything else, reading a copy of the scene so far (`scene`): the stars behind it, bent.
// Texture coordinates run -1..1 across the square, y down like the world.
//
// A point mass bends light so that a star `beta` from it shows up at `theta`, where
// beta = theta - einstein^2 / theta: stars near the hole are pulled out into arcs, one
// right behind it would be a ring `einstein` out, and inside that ring the sky shows
// again, mirrored and squeezed. The bending fades out towards the square's edge, where
// the stars are left where they are.
uniform sampler2D scene;
uniform vec2 center;            // the hole on screen, 0..1 with y from the bottom (set by the game)
uniform vec2 extent;            // half the square on screen, 0..1 (set by the game)
uniform float einstein = 0.25;  // the ring's radius, as a share of the square's half size (set by the game)
uniform float horizon = 0.125;  // the black disk's, the same way (set by the game)

vec2 onScreen(vec2 p) {
    return center + vec2(p.x, -p.y) * extent;
}

void main() {
    vec2 p = gl_TexCoord[0].xy;
    float r = length(p);
    float fade = 1.0 - smoothstep(0.5, 1.0, r);
    // inside the black disk (drawn over this) the bending stops growing, so nothing blows up
    float bend = einstein * einstein / max(r * r, horizon * horizon) * fade;
    gl_FragColor = texture2D(scene, onScreen(p * (1.0 - bend)));
}
