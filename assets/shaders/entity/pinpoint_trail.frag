#version 120
// Entity material, for a ribbon of vertices: the thin line Pinpoint of Light leaves behind
// (scripts/lua/spells/pinpoint.lua builds the ribbon). It is white-hot down the middle,
// pale blue at its soft edges, and fades toward its tail.
// It has no texture: the ribbon's texture coordinates say where a pixel is, x from the
// head (0) to the tail (1) and y from one edge (0) to the other (1).
uniform vec3 core = vec3(1.0, 1.0, 1.0);
uniform vec3 edge = vec3(0.6, 0.8, 1.0);
uniform float thickness = 0.35; // how much of its width is the white-hot middle, 0-1

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    float across = 1.0 - abs(uv.y * 2.0 - 1.0);       // 1 down the middle, 0 at the edges
    float along = 1.0 - clamp(uv.x, 0.0, 1.0);         // 1 at the head, 0 at the tail
    float hot = smoothstep(1.0 - thickness, 1.0, across) * along;
    float alpha = smoothstep(0.0, 0.8, across) * along * along;
    gl_FragColor = vec4(mix(edge, core, hot) * gl_Color.rgb, alpha * gl_Color.a);
}
