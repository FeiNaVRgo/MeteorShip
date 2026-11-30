#version 120
// Entity: the sprite flashes towards `color` and fades back over the effect.
uniform sampler2D source;
uniform float progress;
uniform vec3 color = vec3(1.0);
uniform float amount = 0.85;

void main() {
    vec4 pixel = texture2D(source, gl_TexCoord[0].xy) * gl_Color;
    float flash = amount * (1.0 - progress);
    gl_FragColor = vec4(mix(pixel.rgb, color, flash), pixel.a);
}
