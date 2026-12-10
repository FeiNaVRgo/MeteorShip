#version 120
// Writes sprites' normals into the normal buffer: each one's normal map, turned to match
// its entity, at the sprite's own alpha. Normal maps are stored the usual way (green =
// up); the buffer holds them in world directions (y down, z out of the screen).
//
// Sprites with the same textures are drawn together in one batch (DrawingSystem), so
// what differs between them comes in the vertex colour:
//   red, green  the entity's rotation as 16 bits of a full turn, red the high byte
//   blue        1 when the sprite is mirrored (its x axis flipped)
//   alpha       the sprite's alpha
uniform sampler2D source;  // the normal map
uniform sampler2D albedo;  // the sprites' own texture, for their shape
uniform float depth;       // how strongly bumps tilt the surface

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    float alpha = texture2D(albedo, uv).a * gl_Color.a;
    float turn = (floor(gl_Color.r * 255.0 + 0.5) * 256.0 + floor(gl_Color.g * 255.0 + 0.5)) / 65536.0;
    float angle = turn * 6.283185307;
    vec2 rotation = vec2(cos(angle), sin(angle));
    vec3 n = texture2D(source, uv).rgb * 2.0 - 1.0;
    n.y = -n.y;
    if (gl_Color.b > 0.5) n.x = -n.x;
    n.xy = vec2(n.x * rotation.x - n.y * rotation.y, n.x * rotation.y + n.y * rotation.x);
    n.xy *= depth;
    n = normalize(vec3(n.xy, max(n.z, 0.001)));
    gl_FragColor = vec4(n * 0.5 + 0.5, alpha);
}
