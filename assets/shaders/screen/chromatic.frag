#version 120
// Screen: red and blue split apart away from `center`, then settle back.
uniform sampler2D source;
uniform float progress;
uniform vec2 center;
uniform float strength = 0.006;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    float fade = 1.0 - progress;
    vec2 offset = (uv - center) * strength * 2.0 * fade * fade;
    float r = texture2D(source, uv + offset).r;
    float g = texture2D(source, uv).g;
    float b = texture2D(source, uv - offset).b;
    gl_FragColor = vec4(r, g, b, 1.0);
}
