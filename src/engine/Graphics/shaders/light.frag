// One point light (RenderPipeline::addLight): a soft circle. gl_TexCoord runs -1..1
// across the light's square (y down), gl_Color is its colour * intensity / headroom.
// With normal maps, a surface facing the light gets more of it and one facing away
// less; flat surfaces and empty space get exactly the plain circle.
uniform sampler2D normals;   // the normal buffer (world directions times coverage, a = coverage)
uniform vec2 resolution;     // the light buffer's size, to find this pixel in it
uniform float normalStrength;
uniform float lightHeight;   // the light's height above the plane, in radii

void main() {
    vec2 offset = gl_TexCoord[0].xy;
    float d2 = dot(offset, offset);
    // the square's corners are past the circle's edge: they would add nothing
    if (d2 >= 1.0) discard;
    float falloff = 1.0 - d2;
    falloff *= falloff; // smooth all the way to the edge, bright in the middle

    float shade = 1.0;
    if (normalStrength > 0.0) {
        vec4 encoded = texture2D(normals, gl_FragCoord.xy / resolution);
        // what no sprite covered faces the camera
        encoded.rgb += vec3(128.0 / 255.0, 128.0 / 255.0, 1.0) * (1.0 - encoded.a);
        vec3 n = encoded.rgb * 2.0 - 1.0;
        vec3 towardsLight = normalize(vec3(-offset, lightHeight));
        // relative to a flat surface, so normal maps only move light around
        float facing = max(dot(n, towardsLight), 0.0) / max(towardsLight.z, 0.2);
        shade = mix(1.0, clamp(facing, 0.0, 2.5), encoded.a * min(normalStrength, 1.0));
    }
    gl_FragColor = vec4(gl_Color.rgb * falloff * shade, 1.0);
}
