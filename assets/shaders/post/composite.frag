// Puts the frame together: the scene, plus the glow copy and its bloom, plus a light
// vignette. The light is added with a soft shoulder (1 - exp(-x)) scaled by how much
// room the pixel has left below white, so bright overlaps glow instead of clipping
// to flat white.
uniform sampler2D scene;
uniform sampler2D emissive;
uniform sampler2D bloom;
uniform float emissiveStrength;
uniform float bloomStrength;
uniform float vignette;
uniform int view; // 0 final, 1 scene only, 2 emissive buffer, 3 bloom only (F2)

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec3 base = texture2D(scene, uv).rgb;
    vec3 glow = texture2D(emissive, uv).rgb;
    vec3 blurred = texture2D(bloom, uv).rgb;

    if (view == 1) { gl_FragColor = vec4(base, 1.0); return; }
    if (view == 2) { gl_FragColor = vec4(glow, 1.0); return; }
    if (view == 3) { gl_FragColor = vec4(1.0 - exp(-blurred * bloomStrength * 2.0), 1.0); return; }

    vec3 light = glow * emissiveStrength + blurred * bloomStrength;
    vec3 color = base + (1.0 - base) * (1.0 - exp(-light));

    // uv is 0..1 over the screen (flipped in y, which a round vignette doesn't mind)
    float edge = length(uv - 0.5) * 1.41421; // 0 in the centre, 1 in the corners
    color *= 1.0 - vignette * smoothstep(0.4, 1.0, edge);

    gl_FragColor = vec4(color, 1.0);
}
