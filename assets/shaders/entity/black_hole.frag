#version 120
// Entity material: a black hole (scripts/lua/bodies/black_holes.lua, CUSTOM_ENTITIES.md).
// It is drawn on a square under everything else whose texture coordinates count the
// hole's radius from its centre (-size..size, y down), so 1.0 is the edge of the black
// disk you see, whatever the hole's size.
//
// Every pixel follows its ray of light back past the hole: a null geodesic around a
// non-rotating black hole, stepped by orbital angle (u'' = 1.5u^2 - u, u = Schwarzschild
// radius / distance; Bruneton 2020, arXiv:2010.08735). A ray that falls in is black, one
// that crosses the accretion disk takes the disk's light there, one that gets away is
// left clear for the stars behind (bent by gravitational_lens.frag). So, as for a real
// one, the disk's far side shows bent over and under the black disk, the more the
// more the disk is tilted, and thin rings of light that went round it hug its edge.
//
// The disk: gas turning faster the closer in it is, in streaks and spiral arms, hottest
// at its inner edge; the side coming towards the viewer is brighter.

uniform float time;
uniform float seed = 0.0;         // per hole (set by the game), so no two look alike
uniform float size = 6.0;         // how far the square reaches, in radii (set by the game)

uniform float tilt = 0.3;         // radians between the view and the disk's axis: 0 looks straight down on it, 1.45 nearly edge on
uniform float inner = 1.2;        // where the disk begins, in radii of the black disk
uniform float outer = 4.0;        // where it has faded out
uniform vec3 hotColor = vec3(1.0, 0.93, 0.8);   // its inner edge, and whatever comes towards you
uniform vec3 coolColor = vec3(1.0, 0.42, 0.12); // its outer parts
uniform vec3 ringColor = vec3(1.0, 0.85, 0.65); // the thin ring of light at the black disk's edge
uniform float brightness = 1.4;
uniform float ring = 0.6;         // how bright that ring is
uniform float spin = 0.8;         // how fast the inner edge turns, radians a second; negative turns the other way
uniform float arms = 2.0;         // spiral arms in the gas (0: none)
uniform float twist = 3.0;        // how tightly they wind
uniform float armStrength = 0.35; // how much they stand out
uniform float turbulence = 0.7;   // 0 smooth gas, 1 clumpy and streaked
uniform float beaming = 3.0;      // how much brighter the side turning towards you is
uniform float halo = 0.3;         // a soft haze around the whole hole

const float PI = 3.14159265;
// the black disk's radius in Schwarzschild radii: no ray aimed closer gets away
const float SHADOW = 2.5980762;
// orbital angle per step: big while the path is still nearly straight, small close in,
// where it bends hard
const float STEP_FAR = 0.22;
const float STEP_NEAR = 0.04;
const int STEPS = 120;            // enough for the rays that go round it twice

// ---- the ray -------------------------------------------------------------------------

vec2 orbitRate(vec2 state) {
    return vec2(state.y, 1.5 * state.x * state.x - state.x);
}

vec2 orbitStep(vec2 state, float angle) {
    vec2 a = orbitRate(state);
    vec2 b = orbitRate(state + 0.5 * angle * a);
    vec2 c = orbitRate(state + 0.5 * angle * b);
    vec2 d = orbitRate(state + angle * c);
    return state + (angle / 6.0) * (a + 2.0 * b + 2.0 * c + d);
}

// The ray through screen point q (Schwarzschild radii from the centre, y down), traced
// back from a distant camera looking down at the disk `tilt` off its axis. The disk lies
// in the x-z plane. Returns xy: where it crossed the disk (in the disk's plane), z: how
// much the gas's motion brightens it there, w: 0 it got away, 1 it fell in, 2 the disk.
vec4 trace(vec2 q) {
    float innerEdge = 1.0 / (inner * SHADOW);
    float outerEdge = 1.0 / (outer * SHADOW);
    // A ray aimed |q| from the middle comes closest where u^2 (1 - u) = 1 / |q|^2; one that
    // stays outside the disk's outer edge can't cross it, so it gets away untraced (about
    // a sixth of the rays that were traced, in a ring at the edge of the disk's reach)
    if (dot(q, q) * outerEdge * outerEdge * (1.0 - outerEdge) > 1.02) return vec4(0.0);
    float c = cos(tilt);
    float s = sin(tilt);
    vec3 toCamera = vec3(0.0, c, s);
    vec3 up = vec3(0.0, s, -c); // the disk's far side is up on screen
    vec3 origin = 100.0 * toCamera + vec3(q.x, 0.0, 0.0) - up * q.y;
    vec3 direction = -toCamera;
    float distance = length(origin);
    vec3 radial = origin / distance;
    vec3 side = direction - dot(direction, radial) * radial;
    float sine = length(side);
    if (sine < 1e-6) return vec4(0.0, 0.0, 0.0, 1.0); // dead centre
    side /= sine;
    float u = 1.0 / distance;
    vec2 orbit = vec2(u, -dot(direction, radial) * u * sqrt(1.0 - u) / sine);
    // the ray's plane meets the disk's every half turn
    float crossing = mod(atan(-radial.y, side.y), PI);
    float phi = 0.0;
    for (int i = 0; i < STEPS; ++i) {
        float step = mix(STEP_FAR, STEP_NEAR, smoothstep(0.06, 0.35, orbit.x));
        vec2 next = orbitStep(orbit, step);
        if (phi + step >= crossing) {
            vec2 at = orbitStep(orbit, clamp(crossing - phi, 0.0, step));
            if (at.x > outerEdge && at.x < innerEdge * 1.04) {
                vec3 er = cos(crossing) * radial + sin(crossing) * side;
                vec3 ep = -sin(crossing) * radial + cos(crossing) * side;
                vec3 view = normalize(at.y * er - at.x * sqrt(max(1.0 - at.x, 0.0)) * ep);
                vec3 p = er / at.x;
                float r = max(length(p), 1.6);
                float speed = inversesqrt(2.0 * (r - 1.0));
                vec3 tangent = vec3(-p.z, 0.0, p.x) / r * (spin < 0.0 ? -1.0 : 1.0);
                // the Doppler part only: gravity's own reddening would just dim the middle
                float doppler = 1.0 / (1.0 - speed * dot(tangent, view));
                return vec4(p.xz, doppler, 2.0);
            }
            crossing += PI;
        }
        if (next.x >= 1.0) return vec4(0.0, 0.0, 0.0, 1.0);
        if (next.x <= 0.0) return vec4(0.0);
        // past its closest approach and beyond the disk: it only gets further away
        if (next.y < 0.0 && next.x < outerEdge) return vec4(0.0);
        orbit = next;
        phi += step;
    }
    return vec4(0.0, 0.0, 0.0, 1.0); // still going round: as good as fallen in
}

// ---- the gas -------------------------------------------------------------------------

float hash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031 + seed * 0.0173);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// value noise that wraps every `period` cells along y, so it closes around the disk
float wrappedNoise(vec2 p, float period) {
    vec2 cell = floor(p);
    vec2 f = fract(p);
    vec2 w = f * f * (3.0 - 2.0 * f);
    float y0 = mod(cell.y, period);
    float y1 = mod(cell.y + 1.0, period);
    float a = hash(vec2(cell.x, y0));
    float b = hash(vec2(cell.x + 1.0, y0));
    float c = hash(vec2(cell.x, y1));
    float d = hash(vec2(cell.x + 1.0, y1));
    return mix(mix(a, b, w.x), mix(c, d, w.x), w.y);
}

// streaks: fine across the radius, long along the orbit. turns: 0..1 around
float gas(float r, float turns, float layer) {
    vec2 p = vec2(log(r) * 7.0 + layer * 7.31, turns * 12.0);
    float period = 12.0;
    float sum = 0.0;
    float amplitude = 0.5;
    float total = 0.0;
    for (int i = 0; i < 4; ++i) {
        sum += amplitude * wrappedNoise(p, period);
        total += amplitude;
        p *= 2.0;
        period *= 2.0;
        amplitude *= 0.5;
    }
    return sum / total;
}

// The gas at radius r (radii of the black disk) and angle az, each ring turning at its
// own orbital speed. Turning one picture differently at every radius would wind it up
// tighter forever, so two copies take turns: each winds for a while, fades out, and comes
// back unwound as a new picture while the other carries on.
float swirl(float r, float az) {
    float omega = spin * pow(inner / max(r, 0.3), 1.5);
    const float PERIOD = 7.0;
    float sum = 0.0;
    float weights = 0.0;
    for (int k = 0; k < 2; ++k) {
        float cycle = time / PERIOD + 0.5 * float(k);
        float phase = fract(cycle);
        float weight = 1.0 - abs(2.0 * phase - 1.0);
        float turned = az - omega * phase * PERIOD;
        float layer = mod(floor(cycle), 61.0) * 2.0 + float(k);
        sum += weight * (gas(r, turned / (2.0 * PI), layer) - 0.5);
        weights += weight * weight;
    }
    // two pictures half and half have less contrast than one; this keeps it even
    return clamp(0.5 + sum / sqrt(max(weights, 1e-4)), 0.0, 1.0);
}

// the disk's light at point p of its plane (Schwarzschild radii), brightened by doppler
vec3 diskLight(vec2 p, float doppler) {
    float r = length(p) / SHADOW;
    float az = atan(p.y, p.x);
    float body = smoothstep(inner * 0.97, inner * 1.12, r) * (1.0 - smoothstep(mix(inner, outer, 0.4), outer, r));
    float falloff = pow(inner / r, 1.5);
    float density = mix(1.0, 0.2 + 1.6 * swirl(r, az), turbulence);
    float armCount = floor(arms + 0.5);
    float spiral = 1.0;
    if (armCount > 0.0) spiral += armStrength * cos(armCount * (az - 0.3 * spin * time) - twist * log(r));
    float heat = clamp((r - inner) / max(outer - inner, 0.01), 0.0, 1.0);
    vec3 color = mix(hotColor, coolColor, sqrt(heat));
    color = mix(color, hotColor, clamp(doppler - 1.0, 0.0, 1.0) * 0.6);
    return color * brightness * body * falloff * density * max(spiral, 0.0) * pow(doppler, beaming);
}

// ---- the picture ---------------------------------------------------------------------

void main() {
    vec2 point = gl_TexCoord[0].xy;
    float d = length(point);
    float aa = max(fwidth(d), 1e-4);

    vec3 light = vec3(0.0);
    // the disk's light only comes from within its own reach, a little grown by the bending
    if (d < outer * 1.15) {
        vec4 hit = trace(point * SHADOW);
        if (hit.w > 1.5) light = diskLight(hit.xy, hit.z);
    }
    // every ray aimed inside the black disk falls in, however the disk is tilted
    float hole = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, d);
    float edge = (d - 1.02) / (0.025 + aa);
    light += ring * ringColor * exp(-edge * edge);
    light += halo * 0.25 * coolColor * exp(-2.0 * max(d - 1.0, 0.0)) * (1.0 - hole);
    light *= 1.0 - smoothstep(size * 0.75, size, d); // nothing at the square's edge

    // a soft shoulder instead of clipping, so bright gas keeps its colour and only the
    // hottest edge goes white
    light = vec3(1.0) - exp(-light);
    // alpha blending that adds the light over the stars: rgb * a = the light
    float cover = max(light.r, max(light.g, light.b));
    float alpha = max(hole, cover);
    vec3 color = alpha > 0.0 ? light / alpha : vec3(0.0);
    gl_FragColor = vec4(color * gl_Color.rgb, alpha * gl_Color.a);
}
