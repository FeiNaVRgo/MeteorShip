#version 120
// Screen: a ring that grows out of `center`, bending the picture as it passes.
uniform sampler2D source;
uniform float progress;
uniform vec2 center;
uniform vec2 resolution;
uniform float strength = 0.03;  // how far the ring pushes pixels (fraction of screen height)
uniform float size = 0.3;       // radius it reaches at the end (fraction of screen height)
uniform float thickness = 0.06;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec2 aspect = vec2(resolution.x / resolution.y, 1.0);
    vec2 d = (uv - center) * aspect;
    float dist = length(d);
    float ring = dist - progress * size;
    float band = 1.0 - smoothstep(0.0, thickness, abs(ring));
    // fades in over the first moments, so the ring doesn't pinch the explosion's centre
    float fade = (1.0 - progress) * smoothstep(0.0, 0.15, progress);
    vec2 direction = dist > 0.0001 ? d / dist : vec2(0.0);
    vec2 offset = direction * strength * band * fade / aspect;
    vec3 color = texture2D(source, uv - offset).rgb;
    color += band * fade * 0.04; // a faint bright edge
    gl_FragColor = vec4(color, 1.0);
}
