#version 120
// Entity material, for a projectile: Pinpoint of Light's white-hot point
// (assets/entities/spells/pinpoint_of_light.json). It flickers fast, and in the last part
// of its life it swells and burns brighter: the speck about to go off.
// The sprite must be one frame, drawn centred, with room around it to swell into.
uniform sampler2D source;
uniform float time;
uniform float life;           // 1 when fired, 0 when it goes off
uniform vec2 velocity;        // only to give each shot its own flicker
uniform float flicker = 0.35; // how far the brightness dips, 0-1
uniform float rate = 30.0;    // flickers per second
uniform float swell = 0.15;   // the share of its life at the end that it swells in
uniform float grow = 0.8;     // how much bigger it is at the end (0.8: 1.8 times)

float hash(float n) {
    return fract(sin(n) * 43758.5453);
}

void main() {
    float ending = 1.0 - clamp(life / max(swell, 0.001), 0.0, 1.0); // 0 .. 1 in its last moments
    float size = 1.0 + grow * ending * ending;
    vec4 pixel = texture2D(source, (gl_TexCoord[0].xy - 0.5) / size + 0.5) * gl_Color;
    float seed = floor(time * rate) + dot(velocity, vec2(0.0131, 0.0173));
    float brightness = mix(1.0 - flicker * hash(seed), 1.0, ending);
    gl_FragColor = vec4(pixel.rgb * brightness, min(1.0, pixel.a * (1.0 + ending)));
}
