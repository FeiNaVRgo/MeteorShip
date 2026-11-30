// Puts the frame together: the scene lit by the light buffer, plus the glow copy and
// its bloom, plus a light vignette. The glow is added with a soft shoulder
// (1 - exp(-x)) scaled by how much room the pixel has left below white, so bright
// overlaps glow instead of clipping to flat white. The glow and light buffers hold
// value / headroom (see RenderPipeline.h).
uniform sampler2D scene;
uniform sampler2D emissive;
uniform sampler2D bloom;
uniform sampler2D light;
uniform float emissiveStrength;
uniform float bloomStrength;
uniform float vignette;
uniform float headroom;
uniform float lightHeadroom;
uniform vec3 ambient;   // the light buffer's level where no light reaches
uniform float scatter;  // how much of the lights' own colour shows on the empty background
uniform float backgroundLight; // how much lights brighten the background itself
uniform int view;       // 0 final, 1 scene only, 2 emissive, 3 bloom only, 4 light (F2)

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 scenePixel = texture2D(scene, uv);
    vec3 base = scenePixel.rgb;
    float solid = scenePixel.a; // 0 = empty space, 1 = something was drawn here
    vec3 glow = texture2D(emissive, uv).rgb * headroom;
    vec3 blurred = texture2D(bloom, uv).rgb * headroom;
    vec3 lightLevel = texture2D(light, uv).rgb * lightHeadroom;

    if (view == 1) { gl_FragColor = vec4(base, 1.0); return; }
    if (view == 2) { gl_FragColor = vec4(1.0 - exp(-glow), 1.0); return; }
    if (view == 3) { gl_FragColor = vec4(1.0 - exp(-blurred * bloomStrength), 1.0); return; }
    if (view == 4) { gl_FragColor = vec4(lightLevel / lightHeadroom, 1.0); return; }

    // Lights multiply objects. Empty space mostly keeps its own colour (multiplying
    // its blue by an orange light only makes murky green) and instead gets a haze in
    // the light's own colour.
    vec3 surfaceLight = mix(mix(vec3(1.0), lightLevel, backgroundLight), lightLevel, solid);
    vec3 added = max(lightLevel - ambient, 0.0);
    vec3 lit = base * surfaceLight + added * scatter;
    lit = clamp(lit, 0.0, 1.0);

    vec3 glowLight = glow * emissiveStrength + blurred * bloomStrength;
    vec3 color = lit + (1.0 - lit) * (1.0 - exp(-glowLight));

    // uv is 0..1 over the screen (flipped in y, which a round vignette doesn't mind)
    float edge = length(uv - 0.5) * 1.41421; // 0 in the centre, 1 in the corners
    color *= 1.0 - vignette * smoothstep(0.4, 1.0, edge);

    // half a step of noise hides the 8-bit banding in wide, faint halos
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    color += (noise - 0.5) / 255.0;

    gl_FragColor = vec4(color, 1.0);
}
