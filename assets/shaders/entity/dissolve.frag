#version 120
// Entity: burns away in a noisy pattern with a hot edge, over the effect's duration.
uniform sampler2D source;
uniform float progress;
uniform vec3 edgeColor = vec3(1.0, 0.55, 0.15);
uniform float edgeWidth = 0.08;
uniform float scale = 40.0; // noise cells across the sprite sheet

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }

float noise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x),
               mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 pixel = texture2D(source, uv) * gl_Color;
    float n = noise(uv * scale) * 0.7 + noise(uv * scale * 2.3) * 0.3;
    float cut = progress * (1.0 + edgeWidth);
    if (n < cut - edgeWidth) discard;
    float edge = 1.0 - smoothstep(0.0, edgeWidth, n - (cut - edgeWidth));
    gl_FragColor = vec4(mix(pixel.rgb, edgeColor, edge * step(0.001, progress)), pixel.a);
}
