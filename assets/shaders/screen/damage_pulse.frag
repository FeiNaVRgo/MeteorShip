#version 120
// Screen: the edges flash `color` and fade (taking damage).
uniform sampler2D source;
uniform float progress;
uniform vec3 color = vec3(0.85, 0.08, 0.08);
uniform float strength = 0.45;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec3 picture = texture2D(source, uv).rgb;
    float edge = smoothstep(0.35, 0.95, length(uv - 0.5) * 1.41421);
    float fade = (1.0 - progress) * (1.0 - progress);
    gl_FragColor = vec4(mix(picture, color, strength * edge * fade), 1.0);
}
