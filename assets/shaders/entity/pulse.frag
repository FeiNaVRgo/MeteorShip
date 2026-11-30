#version 120
// Entity material: a slow pulse of `color` over the sprite, forever (until cleared).
uniform sampler2D source;
uniform float time;
uniform vec3 color = vec3(0.4, 0.8, 1.0);
uniform float speed = 3.0;
uniform float amount = 0.35;

void main() {
    vec4 pixel = texture2D(source, gl_TexCoord[0].xy) * gl_Color;
    float k = amount * (0.5 + 0.5 * sin(time * speed));
    gl_FragColor = vec4(mix(pixel.rgb, color, k), pixel.a);
}
