#version 130
// The sky behind the game (look.json's "sky"; graphics/Starfield.h draws it). A deep, cold
// space: a far galaxy band with dark dust lanes, rare wisps of nebula, now and then another
// galaxy, and five layers of crisp pixel stars, each further away and slower than the last,
// so flying shows depth.
//
// Two stages:
//   0  the smooth light (band, dust, nebulae, galaxies) into a texture a quarter of the
//      screen's size, a strip of it each frame. The game adds it onto the scene stretched.
//   1  the stars: the game draws them as points and small squares, layer by layer, and this
//      shades each one's pixels. A star shows or not depending on how crowded the sky is
//      there (the haze texture's alpha), so the band is full of them and its dust hides them.
// Both leave the scene's alpha at 0, so the composite still treats the sky as empty space.
//
// #version 130 (not 120 like the others) for the integer hashes of the shader-art-coding
// library (the far galaxies use them): they give the same sky on every GPU, where sin() hashes
// don't. The noise reads a texture of random bytes instead, which is far cheaper per pixel.

// 0 the sky; 1 the galaxy band's light, 2 its dust, 3 the nebulae, 4 the star layers (one
// colour each: grey, blue, green, yellow, red from far to near), 5 a heat map of the haze's
// brightness (black 0, blue 0.01, green 0.03, red 0.1, white 1). Change it and press F5.
#define DEBUG_MODE 0

// ---- set by the game ---------------------------------------------------------------------
uniform vec2 resolution;      // the screen, in pixels
uniform vec2 camera;          // the world position at the middle of the screen
uniform float time;           // seconds
uniform float seed = 0.0;     // the run's seed (0..4095): every run sees another part of the sky
uniform int stage = 0;        // 0: the haze, 1: stars
uniform sampler2D haze;       // stage 1: the haze texture
uniform vec2 hazeExtent;      // stage 1: how many screen pixels it covers
// stage 1: the layer being drawn (Starfield.h's StarLayers)
uniform float layerChance;    // the share of its cells with a star in empty space
uniform float layerCrowd;     // how much the band crowds it, 0..1
uniform float layerCap;       // the most cells with a star; the game makes this many
uniform vec2 layerBright;     // its faintest and brightest
uniform float layerArms;      // px the cross of its brightest reaches
uniform float layerHalo;      // px of soft glow (0: none)
uniform float layerFlicker;   // how much it breathes
uniform int layerIndex;       // 0 the furthest
uniform sampler2D noise;      // 256 x 256 random bytes the game makes once, repeating

// Value noise, 0..1: the lattice's random values are the noise texture's texels, and one
// bilinear fetch blends the four around p. Moving the coordinate along a smoothstep first makes
// the blend smooth across texels (C1), as valueNoise's quintic does. One fetch instead of four
// integer hashes, which integrated GPUs pay dearly for.
float texNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    return texture(noise, (i + f * f * (3.0 - 2.0 * f) + 0.5) / 256.0).r;
}

// ---- the look: look.json's "sky" uniforms --------------------------------------------------
uniform float brightness = 1.0;                      // all of it
uniform float bandAngle = -1.0;                      // degrees the galaxy band crosses at; below 0: a new angle every run
uniform float bandWidth = 1.0;                       // how wide the band is
uniform float bandBrightness = 1.0;                  // how bright the band is
uniform vec3 bandCoreColor = vec3(0.95, 0.88, 0.78); // the band's pale middle
uniform vec3 bandEdgeColor = vec3(0.55, 0.68, 1.0);  // its cold edges
uniform float dust = 1.0;                            // how dark its dust lanes are (0: none)
uniform float nebula = 0.35;                         // how much of the sky has nebulae (0: none, 1: all of it)
uniform float nebulaBrightness = 1.0;                // how bright they are
uniform vec3 nebulaColorA = vec3(0.3, 0.6, 0.66);    // teal
uniform vec3 nebulaColorB = vec3(0.45, 0.38, 0.8);   // violet
uniform vec3 nebulaColorC = vec3(0.85, 0.36, 0.45);  // dusty rose, the rare one
uniform vec3 spaceColor = vec3(0.012, 0.016, 0.03);  // the emptiest space
uniform float galaxies = 0.2;                        // the chance of a far galaxy in each patch of sky (0..1)
uniform float starDensity = 1.0;                     // how many stars
uniform float starBrightness = 1.0;                  // how bright they are
uniform float twinkle = 0.3;                         // how much the bright ones breathe (0: still)

// ---- from the shader-art-coding library -----------------------------------------------
// Library code below is bundled from shader-skills (MIT): https://github.com/gokayfem/shader-skills
// ---- shader-skills library: common ----
const float PI  = 3.14159265358979;
const float TAU = 6.28318530717959;
mat2 rot2(float a) {
    vec2 cs = normalize(vec2(cos(a), sin(a)));
    return mat2(cs.x, cs.y, -cs.y, cs.x);
}

// ---- shader-skills library: hash ----
uint pcgHash(uint v) {
    uint state = v * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}
uvec4 pcg4d(uvec4 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    v ^= v >> 16u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    return v;
}
float uintToUnit(uint h) { return float(h >> 8u) * (1.0 / 16777216.0); }
vec2 uintToUnit(uvec2 h) { return vec2(h >> 8u) * (1.0 / 16777216.0); }
vec3 uintToUnit(uvec3 h) { return vec3(h >> 8u) * (1.0 / 16777216.0); }
vec4 uintToUnit(uvec4 h) { return vec4(h >> 8u) * (1.0 / 16777216.0); }
float hash12(vec2 p) {
    uvec2 q = uvec2(ivec2(floor(p)));
    return uintToUnit(pcgHash(q.x + pcgHash(q.y)));
}

// ---- shader-skills library: color ----
vec3 srgbToLinear(vec3 c) {
    c = max(c, 0.0);
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
}
vec3 linearToSrgb(vec3 c) {
    c = max(c, 0.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 blackbody(float kelvin) {
    float T = clamp(kelvin, 1000.0, 15000.0);
    float u = (0.860117757 + 1.54118254e-4 * T + 1.28641212e-7 * T * T) / (1.0 + 8.42420235e-4 * T + 7.08145163e-7 * T * T);
    float v = (0.317398726 + 4.22806245e-5 * T + 4.20481691e-8 * T * T) / (1.0 - 2.89741816e-5 * T + 1.61456053e-7 * T * T);
    float x = 3.0 * u / (2.0 * u - 8.0 * v + 4.0);
    float y = 2.0 * v / (2.0 * u - 8.0 * v + 4.0);
    vec3 xyz = vec3(x / y, 1.0, (1.0 - x - y) / y);
    vec3 rgb = xyz * mat3(3.2406, -1.5372, -0.4986,
                          -0.9689, 1.8758, 0.0415,
                          0.0557, -0.2040, 1.0570);
    rgb = max(rgb, 0.0);
    return rgb / max(max(rgb.r, rgb.g), max(rgb.b, 1e-6));
}

// ---- shader ----

// ---- the sky ---------------------------------------------------------------------------
// Everything is in screen pixels, y down. `px` is a pixel's position on screen (its centre at
// +0.5), `res` the screen size, `camera` the world position at the middle of the screen. Each
// layer of the sky sits at its own depth: it scrolls `depth` times as fast as the camera (1
// would move with the ships, 0 would never move).

// the sky at this depth, in px: the camera's share plus this pixel's offset from the middle
vec2 skyAt(vec2 px, vec2 res, vec2 camera, float depth) {
    return camera * depth + (px - 0.5 * res);
}

// Where this seed's sky starts, -200..200, a different place for each `salt`. A plastic-number
// sequence rather than a hash: it is the same for every pixel, so it should cost next to nothing.
vec2 seedOffset(float salt) {
    return 400.0 * fract(vec2(0.75487767, 0.56984029) * (mod(seed, 4096.0) + 17.0 * salt) + 0.5) - 200.0;
}

// fBm over value noise (texNoise), about -1..1.
float softFbm(vec2 p, int octaves) {
    const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
    float sum = 0.0, amp = 1.0, norm = 0.0;
    for (int i = 0; i < 6; i++) {
        if (i >= octaves) break;
        sum += amp * (2.0 * texNoise(p) - 1.0);
        norm += amp;
        amp *= 0.5;
        p = 2.01 * (turn * p) + vec2(17.13, -3.71);
    }
    return 1.6 * sum / norm;
}

// Ridged fBm over value noise, about 0..1: thin bright crests where the noise crosses its
// middle, each octave weighted by the last so detail gathers along the crests (as the
// library's ridgedFbm, which is over gradient noise).
float softRidges(vec2 p, int octaves) {
    const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
    float sum = 0.0, amp = 0.5, weight = 1.0, norm = 0.0;
    for (int i = 0; i < 6; i++) {
        if (i >= octaves) break;
        float n = 1.0 - abs(2.0 * texNoise(p) - 1.0) * 1.5;
        n = max(n, 0.0);
        n *= n;
        sum += amp * n * weight;
        norm += amp;
        weight = clamp(n * 2.0, 0.0, 1.0);
        amp *= 0.5;
        p = 2.01 * (turn * p) + vec2(17.13, -3.71);
    }
    return sum / norm;
}

// ---- the galaxy band -------------------------------------------------------------------
// A river of starlight too far away to see single stars, crossing the whole sky: clouds of
// light along a pale middle with cold blue edges, a ragged dark rift splitting it along some
// stretches, and thin dust lanes braided along it.
// Returns x: its light, y: how much dust lies in front of it (0..1), z: how much of the light is
// the middle's (for its colour).
vec3 galaxyBand(vec2 px, vec2 res, vec2 camera) {
    vec2 p = skyAt(px, res, camera, 0.03);
    float angle = bandAngle < 0.0 ? PI * fract(0.6180339 * mod(seed, 4096.0) + 0.3) : radians(bandAngle);
    vec2 r = rot2(-angle) * p; // x along the band, y across it
    vec2 offset = seedOffset(1.0);
    float width = max(bandWidth, 0.05);

    // it wanders a little from a straight line, and comes round again very far away
    float across = r.y + 260.0 * width * softFbm(vec2(r.x / 2600.0, 0.5) + offset, 3);
    const float PERIOD = 9000.0;
    across -= PERIOD * floor(across / PERIOD + 0.5);

    float a = across / (115.0 * width), b = across / (330.0 * width);
    float core = exp(-0.5 * a * a);
    float halo = exp(-0.5 * b * b);
    if (halo < 0.003) return vec3(0.0);

    // clouds of stars: bright clumps and dim gaps along it
    vec2 q = vec2(r.x, across) / (300.0 * width) + offset;
    float clouds = 0.5 + 0.5 * softFbm(q, 4);
    clouds = 2.2 * clouds * clouds;
    float light = (0.25 * halo + 0.75 * core) * (0.25 + clouds);

    // Dust. The rift comes and goes along the band (`gate`), wandering and ragged; the lanes
    // run along it everywhere, bent around the clouds and by a slow warp so they don't all
    // lie parallel.
    float gate = smoothstep(0.3, 0.65, texNoise(vec2(r.x / 1800.0, 3.7) + offset));
    vec2 dq = vec2(r.x / (480.0 * width), across / (115.0 * width)) + 1.7 * offset;
    dq += vec2(0.25 * clouds, 0.7 * softFbm(0.35 * dq, 2) - 0.25 * clouds);
    float riftAt = 45.0 * width * softFbm(vec2(r.x / 900.0, 9.1) + offset, 2);
    float riftWidth = 26.0 * width * (0.7 + 0.6 * texNoise(vec2(r.x / 700.0, 2.3) + offset));
    float s = (across - riftAt) / riftWidth;
    float rift = exp(-0.5 * s * s) * gate * smoothstep(-0.4, 0.3, softFbm(1.5 * dq, 2));
    float m = across / (210.0 * width);
    float middle = exp(-0.5 * m * m);
    float lanes = smoothstep(0.5, 0.85, softRidges(dq, 3)) * (0.3 + 0.7 * middle) * (0.4 + 0.6 * gate);
    float dustAmount = clamp(0.9 * rift + 0.75 * lanes, 0.0, 1.0);
    return vec3(light, dustAmount * dust, core / max(core + 0.3 * halo, 1e-4));
}

// ---- nebulae ---------------------------------------------------------------------------
// Rare wisps of cold gas between here and the band. Most of the sky has none.
vec3 nebulae(vec2 px, vec2 res, vec2 camera) {
    if (nebula <= 0.0) return vec3(0.0);
    vec2 n = skyAt(px, res, camera, 0.07) / 650.0 + seedOffset(2.0);
    // this threshold leaves about `nebula` of the sky with some gas
    float region = 0.5 + 0.5 * softFbm(0.35 * n, 2);
    float threshold = mix(0.85, 0.15, clamp(nebula, 0.0, 1.0));
    float mask = smoothstep(threshold, threshold + 0.18, region);
    if (mask <= 0.0) return vec3(0.0);

    // folded, smoky wisps: noise bent by noise
    vec2 warp = vec2(softFbm(n + vec2(3.1, 7.7), 2), softFbm(n + vec2(8.3, 2.9), 2));
    float wisps = 0.5 + 0.5 * softFbm(1.7 * n + 1.1 * warp, 5);
    float density = mask * smoothstep(0.42, 0.9, wisps);
    density *= density;
    // thin bright filaments where the gas folds over
    float folds = pow(max(1.0 - abs(2.0 * wisps - 1.2) * 1.6, 0.0), 6.0) * mask;

    // the colour drifts from teal to violet, rarely to a dusty rose
    float hue = texNoise(0.25 * n + vec2(11.0, 4.0));
    vec3 tint = mix(srgbToLinear(nebulaColorA), srgbToLinear(nebulaColorB), smoothstep(0.35, 0.6, hue));
    tint = mix(tint, srgbToLinear(nebulaColorC), smoothstep(0.72, 0.86, hue));
    return tint * (density + 0.35 * folds) * 0.045 * nebulaBrightness;
}

// ---- far galaxies ----------------------------------------------------------------------
// Now and then a whole other galaxy, a faint smudge with a bright middle and two arms.
vec3 farGalaxies(vec2 px, vec2 res, vec2 camera) {
    const float CELL = 760.0;
    vec2 p = skyAt(px, res, camera, 0.015) + seedOffset(4.0);
    vec2 cell = floor(p / CELL);
    if (hash12(cell + vec2(0.0, 7121.0)) >= galaxies) return vec3(0.0);
    vec4 g = uintToUnit(pcg4d(uvec4(ivec4(ivec2(cell), 3301, 7))));

    vec2 center = (cell + 0.25 + 0.5 * g.xy) * CELL;
    float size = mix(10.0, 26.0, g.z * g.z);  // px, the disk's scale
    float squash = mix(0.22, 1.0, fract(g.w * 7.0)); // seen edge on .. face on
    vec2 q = rot2(TAU * g.w) * (p - center);
    q.y /= squash;
    float r = length(q) / size;
    if (r > 5.0) return vec3(0.0);

    float theta = r > 1e-4 ? atan(q.y, q.x) : 0.0;
    float arms = 0.5 + 0.5 * cos(2.0 * theta - 3.5 * log(r + 0.05) + 40.0 * g.w);
    float disk = exp(-1.8 * r) * mix(0.3, 1.0, arms * smoothstep(0.1, 0.6, r));
    float bulge = exp(-12.0 * r * r);
    vec3 cool = srgbToLinear(vec3(0.62, 0.72, 1.0));
    vec3 warm = srgbToLinear(vec3(1.0, 0.85, 0.62));
    return (0.02 * disk * cool + 0.06 * bulge * warm) * (1.0 - smoothstep(3.0, 5.0, r));
}

// ---- all the smooth light --------------------------------------------------------------
// rgb: linear light; a: how crowded the stars are here (0.25 in empty space, up to 1 in the
// thick of the band, 0 behind a dust lane)
vec4 skyHaze(vec2 px, vec2 res, vec2 camera) {
    vec3 band = galaxyBand(px, res, camera);
    vec3 bandColor = mix(srgbToLinear(bandEdgeColor), srgbToLinear(bandCoreColor), band.z);
    // dust hides the light behind it, the blue a little more
    vec3 throughDust = exp(-band.y * vec3(2.4, 2.6, 2.9));
    vec3 color = srgbToLinear(spaceColor) + band.x * bandColor * 0.05 * bandBrightness * throughDust;
    color *= exp(-0.35 * band.y); // even the faint floor is darker in a lane
    color += nebulae(px, res, camera) + farGalaxies(px, res, camera) * throughDust;
    float crowd = clamp(0.25 + 0.75 * band.x, 0.0, 1.0) * (1.0 - 0.95 * band.y);
    return vec4(color * brightness, crowd);
}

// ---- stars -----------------------------------------------------------------------------
// The stars are points and small squares the game makes (graphics/Starfield.h): one star at
// most in each cell of a layer's grid, on a whole pixel, the layer moving in whole pixels so
// every star stays crisp. Each star brings four random numbers (its vertex colour); the shader
// below decides whether it shows here and what it looks like.

// The colour of a star: mostly white, some orange and red, some blue-white.
vec3 starColor(float t) {
    float kelvin = t < 0.18 ? mix(2800.0, 4600.0, t / 0.18)
                 : t < 0.72 ? mix(5200.0, 8000.0, (t - 0.18) / 0.54)
                            : mix(9000.0, 15000.0, (t - 0.72) / 0.28);
    return mix(vec3(1.0), blackbody(kelvin), 0.8);
}

// The share of a layer's cells that have a star here: `base` in empty space; `crowd` (the
// haze's alpha) packs up to 7 times as many into the galaxy band and hides them behind its
// dust, as much as the layer's `crowdEffect` (0..1) says; never more than `cap`.
float starChance(float base, float crowdEffect, float cap, float crowd) {
    float crowding = crowd < 0.25 ? 4.0 * crowd : 1.0 + 8.0 * (crowd - 0.25);
    return min(base * mix(1.0, crowding, crowdEffect) * max(starDensity, 0.0), cap);
}

// The light of a star at the pixel `offset` whole pixels from it (linear).
//   bright       how bright (about 0..1.3); brighter ones get a longer cross
//   temperature  0..1, its colour (starColor)
//   phase        0..1, when it breathes
//   arms         how many pixels the cross of the brightest reaches
//   halo         px, a soft glow around it (0: none)
//   flicker      how much it breathes, times `twinkle`
vec3 shadeStar(vec2 offset, float bright, float temperature, float phase, float arms, float halo, float flicker) {
    vec2 d = abs(offset);
    float reach = floor(arms * smoothstep(0.35, 1.0, bright) + 0.5);
    float body = 0.0, cross = 0.0;
    if (d.x + d.y < 0.5) {
        body = 1.0;                                     // the star's own pixel
    } else if (min(d.x, d.y) < 0.5 && max(d.x, d.y) <= reach) {
        cross = 0.55 * pow(0.6, max(d.x, d.y) - 1.0);   // its cross, dimmer each pixel out
    } else if (reach >= 2.0 && d.x < 1.5 && d.y < 1.5) {
        body = 0.14;                                    // the corners of a big one
    }
    float glow = halo > 0.0 ? 0.06 * exp(-0.5 * dot(offset, offset) / (halo * halo)) : 0.0;
    if (body + cross + glow < 0.002) return vec3(0.0);
    // the cross breathes more than the middle
    float breath = 1.0 + flicker * twinkle * sin(time * (0.5 + 1.5 * fract(13.0 * phase)) + TAU * phase);
    return starColor(temperature) * bright * ((body + cross * breath) * breath + glow);
}

// ---- putting it together ---------------------------------------------------------------
// soft shoulder: unchanged up to 0.8, then easing towards 1 instead of clipping
vec3 shoulder(vec3 c) {
    vec3 over = max(c - 0.8, 0.0);
    return min(c, 0.8) + 0.2 * (1.0 - exp(-over / 0.2));
}

// What the haze texture holds: the screen colour (sRGB) of the smooth light, and the stars'
// crowding in alpha. The game adds it onto the scene stretched, as it is.
vec4 hazeColor(vec2 px, vec2 res, vec2 camera) {
    vec4 haze = skyHaze(px, res, camera);
    return vec4(linearToSrgb(shoulder(haze.rgb)), haze.a);
}

// What the debug views show of the smooth light (DEBUG_MODE, top of the file): 1 the galaxy
// band's light, 2 its dust, 3 the nebulae, 5 a heat map of its brightness. (4 colours the
// stars by layer instead.)
vec3 hazeDebug(vec2 px, vec2 res, vec2 camera) {
    if (DEBUG_MODE == 1) return vec3(galaxyBand(px, res, camera).x);
    if (DEBUG_MODE == 2) return vec3(galaxyBand(px, res, camera).y);
    if (DEBUG_MODE == 3) return sqrt(nebulae(px, res, camera) / 0.045);
    if (DEBUG_MODE != 5) return vec3(0.0);
    float l = luminance(skyHaze(px, res, camera).rgb);
    // linear brightness: black 0, blue 0.01, green 0.03, red 0.1, white 1
    return l < 0.01 ? mix(vec3(0.0), vec3(0.0, 0.0, 1.0), l / 0.01)
         : l < 0.03 ? mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 0.0), (l - 0.01) / 0.02)
         : l < 0.1  ? mix(vec3(0.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), (l - 0.03) / 0.07)
                    : mix(vec3(1.0, 0.0, 0.0), vec3(1.0), clamp((l - 0.1) / 0.9, 0.0, 1.0));
}

// ---- the game's entry --------------------------------------------------------------------
void main() {
    if (stage == 0) {
        // the haze texture: each texel's coordinates are the screen pixel it stands for
        vec2 px = gl_TexCoord[0].xy;
        if (DEBUG_MODE != 0) {
            gl_FragColor = vec4(hazeDebug(px, resolution, camera), skyHaze(px, resolution, camera).a);
            return;
        }
        gl_FragColor = hazeColor(px, resolution, camera);
        return;
    }

    // a star: its vertex colour holds its four random numbers, its texture coordinates how far
    // this pixel is from it
    if (DEBUG_MODE >= 1 && DEBUG_MODE <= 3) discard;
    vec4 star = gl_Color; // r brightness, g colour, b whether it shows, a when it breathes
    // render textures are stored upside down: gl_FragCoord.y and the haze's v count from the bottom
    vec2 screen = vec2(gl_FragCoord.x, resolution.y - gl_FragCoord.y);
    float crowd = texture(haze, vec2(screen.x / hazeExtent.x, 1.0 - screen.y / hazeExtent.y)).a;
    if ((star.b + 0.5 / 255.0) * layerCap >= starChance(layerChance, layerCrowd, layerCap, crowd)) discard;
    float bright = mix(layerBright.x, layerBright.y, star.r * star.r * star.r);
    vec3 light = shadeStar(floor(gl_TexCoord[0].xy), bright, star.g, star.a, layerArms, layerHalo, layerFlicker);
    if (max(light.r, max(light.g, light.b)) <= 0.0) discard;
    if (DEBUG_MODE == 4) {
        vec3 layerColors[5] = vec3[5](vec3(0.4), vec3(0.2, 0.4, 1.0), vec3(0.2, 1.0, 0.3), vec3(1.0, 0.9, 0.2), vec3(1.0, 0.2, 0.2));
        gl_FragColor = vec4(layerColors[clamp(layerIndex, 0, 4)], 0.0);
        return;
    }
    gl_FragColor = vec4(linearToSrgb(shoulder(light * starBrightness * brightness)), 0.0);
}
