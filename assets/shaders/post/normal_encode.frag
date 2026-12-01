#version 120
// Writes one sprite's normals into the normal buffer: its normal map, turned to match
// the entity, at the sprite's own alpha. Normal maps are stored the usual way (green =
// up); the buffer holds them in world directions (y down, z out of the screen).
uniform sampler2D source;  // the normal map
uniform sampler2D albedo;  // the sprite's own texture, for its shape
uniform vec2 rotation;     // cos and sin of the entity's rotation
uniform vec2 flip;         // the sign of its scale
uniform float depth;       // how strongly bumps tilt the surface

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    float alpha = texture2D(albedo, uv).a * gl_Color.a;
    vec3 n = texture2D(source, uv).rgb * 2.0 - 1.0;
    n.y = -n.y;
    n.xy *= flip;
    n.xy = vec2(n.x * rotation.x - n.y * rotation.y, n.x * rotation.y + n.y * rotation.x);
    n.xy *= depth;
    n = normalize(vec3(n.xy, max(n.z, 0.001)));
    gl_FragColor = vec4(n * 0.5 + 0.5, alpha);
}
