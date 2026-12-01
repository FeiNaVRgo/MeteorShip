#version 120
// Entity material: the sprite looks more battered as its health falls, darker and with
// hot, flickering cracks. `health` (0..1) comes from the game, which sets it for every
// entity shader that declares it (SHADERS.md, "Entity state"). Put it on an enemy with
//   "effects": { "spawn": [ { "material": "damage_wear" } ] }
uniform sampler2D source;
uniform float time;
uniform float health;
uniform vec3 crackColor = vec3(1.0, 0.45, 0.1);
uniform float crackSize = 30.0; // cells across the texture; higher = finer cracks

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 pixel = texture2D(source, uv) * gl_Color;
    float damage = clamp(1.0 - health, 0.0, 1.0);
    vec3 rgb = pixel.rgb * (1.0 - 0.45 * damage);
    // more cells turn into cracks the more damage it has taken
    float cell = hash(floor(uv * crackSize));
    float crack = step(1.0 - damage * 0.6, cell);
    float flicker = 0.6 + 0.4 * sin(time * 9.0 + cell * 20.0);
    gl_FragColor = vec4(mix(rgb, crackColor, crack * flicker * damage), pixel.a);
}
