// Bloom, up pass: a smooth 8-tap tent filter of a half-size source, added onto the
// level above it (the blend is additive, see RenderPipeline::blurEmissive).
uniform sampler2D source;
uniform vec2 texel; // 1 / source size

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec2 h = texel;
    vec3 sum = texture2D(source, uv + vec2(-2.0 * h.x, 0.0)).rgb;
    sum += texture2D(source, uv + vec2( 2.0 * h.x, 0.0)).rgb;
    sum += texture2D(source, uv + vec2(0.0, -2.0 * h.y)).rgb;
    sum += texture2D(source, uv + vec2(0.0,  2.0 * h.y)).rgb;
    sum += texture2D(source, uv + vec2(-h.x, -h.y)).rgb * 2.0;
    sum += texture2D(source, uv + vec2( h.x, -h.y)).rgb * 2.0;
    sum += texture2D(source, uv + vec2(-h.x,  h.y)).rgb * 2.0;
    sum += texture2D(source, uv + vec2( h.x,  h.y)).rgb * 2.0;
    gl_FragColor = vec4(sum / 12.0, 1.0);
}
