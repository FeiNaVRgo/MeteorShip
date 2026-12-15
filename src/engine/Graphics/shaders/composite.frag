// Puts the frame together: the scene lit by the light buffer, plus the glow copy and
// its bloom, plus a light vignette, then the look's colour grading. The glow is added with a soft shoulder
// (1 - exp(-x)) scaled by how much room the pixel has left below white, so bright
// overlaps glow instead of clipping to flat white. The glow and light buffers hold
// value / headroom (see RenderPipeline.h).
//
// Space (scene) is full resolution. Everything else is on the pixel grid and is read
// one grid pixel at a time, at that pixel's centre, so each art pixel comes out one
// flat square whatever the sprite's angle; only the bloom and the lights on empty
// space are read smoothly.
//
// Most of the screen is empty space, where nothing glows and there are no normals, so
// those two buffers are only read where something was drawn.
uniform sampler2D scene;       // space, alpha 0
uniform sampler2D objects;     // everything else on the grid, premultiplied
uniform vec4 gridMap;          // screen uv -> grid uv: uv * xy + zw
uniform vec2 gridSize;         // the grid's targets' size in pixels
uniform sampler2D emissive;
uniform sampler2D bloom;
uniform sampler2D light;
uniform sampler2D normals;     // world-space normals times coverage (a), over nothing (normal maps)
uniform float normalStrength;
uniform vec3 sunDirection;     // towards the sun (y down, z out of the screen)
uniform vec3 sunColor;         // its colour * intensity
uniform float emissiveStrength;
uniform float bloomStrength;
uniform float vignette;
uniform float headroom;
uniform float lightHeadroom;
uniform vec3 ambient;   // the light level where no light reaches
uniform vec3 ambientLevel; // the same as the light buffer would store it; the buffer holds only the lights
uniform float scatter;  // how much of the lights' own colour shows on the empty background
uniform float backgroundLight; // how much lights brighten the background itself
// colour grading (look.json's "grade"), as the grade screen shader does it
uniform float contrast;   // 1 = unchanged
uniform float saturation; // 1 = unchanged, 0 = grey
uniform float brightness; // added
uniform vec3 tint;        // multiplied
// How much of a light's boost objects take (1 = all of it). Light-coloured pixel art
// turns white quickly when lights multiply it fully, so they take part of it.
const float LightResponse = 0.6;
// Where lit surfaces start easing towards white instead of clipping.
const float HighlightKnee = 0.5;
// the normal of a flat surface facing the camera, as the normal buffer stores it
const vec3 FlatNormal = vec3(128.0 / 255.0, 128.0 / 255.0, 1.0);

uniform int view;       // 0 final, 1 scene, 2 emissive, 3 bloom, 4 light, 5 normals (F2)

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec2 gridUv = uv * gridMap.xy + gridMap.zw;
    vec2 cell = (floor(gridUv * gridSize) + 0.5) / gridSize; // this grid pixel's centre
    vec4 object = texture2D(objects, cell);
    vec3 base = object.rgb + texture2D(scene, uv).rgb * (1.0 - object.a);
    float solid = object.a; // 0 = empty space, 1 = something was drawn here
    vec3 blurred = texture2D(bloom, gridUv).rgb * headroom;
    // Glow and normals only exist where something was drawn (whatever glows is also
    // drawn into objects). Objects take one light level per grid pixel, empty space a
    // smooth one.
    vec3 glow = vec3(0.0);
    vec4 encodedNormal = vec4(0.0);
    vec3 lights;
    if (solid > 0.0) {
        glow = texture2D(emissive, cell).rgb * headroom;
        encodedNormal = texture2D(normals, cell);
        lights = texture2D(light, cell).rgb;
    } else {
        lights = texture2D(light, gridUv).rgb;
    }
    vec3 lightLevel = min(ambientLevel + lights * lightHeadroom, lightHeadroom);
    // what no sprite covered faces the camera
    encodedNormal.rgb += FlatNormal * (1.0 - encodedNormal.a);

    if (view == 1) { gl_FragColor = vec4(base, 1.0); return; }
    if (view == 2) { gl_FragColor = vec4(1.0 - exp(-glow), 1.0); return; }
    if (view == 3) { gl_FragColor = vec4(1.0 - exp(-blurred * bloomStrength), 1.0); return; }
    if (view == 4) { gl_FragColor = vec4(lightLevel / lightHeadroom, 1.0); return; }
    if (view == 5) { gl_FragColor = vec4(encodedNormal.rgb * encodedNormal.a, 1.0); return; }

    // the sun only moves light around on shaped surfaces: brighter where they face
    // it, darker where they face away, unchanged where flat
    vec3 n = encodedNormal.rgb * 2.0 - 1.0;
    float sunFacing = max(dot(n, sunDirection), 0.0) - sunDirection.z;
    lightLevel += sunColor * sunFacing * encodedNormal.a * min(normalStrength, 1.0);

    // Lights multiply objects. Empty space mostly keeps its own colour (multiplying
    // its blue by an orange light only makes murky green) and instead gets a haze in
    // the light's own colour.
    vec3 objectLight = 1.0 + (lightLevel - 1.0) * LightResponse;
    vec3 surfaceLight = mix(mix(vec3(1.0), lightLevel, backgroundLight), objectLight, solid);
    vec3 added = max(lightLevel - ambient, 0.0);
    // A soft shoulder: unchanged up to the knee, then easing towards white, so a
    // brightly lit hull keeps its colour and detail instead of clipping flat.
    vec3 litSurface = base * surfaceLight;
    vec3 over = max(litSurface - HighlightKnee, 0.0);
    litSurface = min(litSurface, HighlightKnee) + (1.0 - HighlightKnee) * (1.0 - exp(-over / (1.0 - HighlightKnee)));
    vec3 lit = litSurface + added * scatter;
    lit = clamp(lit, 0.0, 1.0);

    vec3 glowLight = glow * emissiveStrength + blurred * bloomStrength;
    vec3 color = lit + (1.0 - lit) * (1.0 - exp(-glowLight));

    // uv is 0..1 over the screen (flipped in y, which a round vignette doesn't mind)
    float edge = length(uv - 0.5) * 1.41421; // 0 in the centre, 1 in the corners
    color *= 1.0 - vignette * smoothstep(0.4, 1.0, edge);

    // half a step of noise hides the 8-bit banding in wide, faint halos
    float noise = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    color = clamp(color + (noise - 0.5) / 255.0, 0.0, 1.0);

    // the grading, here rather than as a screen shader of its own: a whole extra pass
    // over the screen cost 4-10 ms a frame on integrated GPUs
    float grey = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(vec3(grey), color, saturation);
    color = (color - 0.5) * contrast + 0.5 + brightness;
    gl_FragColor = vec4(clamp(color * tint, 0.0, 1.0), 1.0);
}
