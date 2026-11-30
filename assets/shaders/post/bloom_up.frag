// Bloom, up pass: this level (weighted) plus a smooth 8-tap tent filter of the
// accumulated half-size level below it. See RenderPipeline::blurEmissive.
uniform sampler2D source;  // this level's down-pass result, same size as the target
uniform sampler2D smaller; // the level below, already holding every smaller blur
uniform vec2 texel;        // 1 / size of `smaller`
uniform float weight;
uniform float smallerWeight;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec2 h = texel;
    vec3 sum = texture2D(smaller, uv + vec2(-2.0 * h.x, 0.0)).rgb;
    sum += texture2D(smaller, uv + vec2( 2.0 * h.x, 0.0)).rgb;
    sum += texture2D(smaller, uv + vec2(0.0, -2.0 * h.y)).rgb;
    sum += texture2D(smaller, uv + vec2(0.0,  2.0 * h.y)).rgb;
    sum += texture2D(smaller, uv + vec2(-h.x, -h.y)).rgb * 2.0;
    sum += texture2D(smaller, uv + vec2( h.x, -h.y)).rgb * 2.0;
    sum += texture2D(smaller, uv + vec2(-h.x,  h.y)).rgb * 2.0;
    sum += texture2D(smaller, uv + vec2( h.x,  h.y)).rgb * 2.0;
    vec3 color = texture2D(source, uv).rgb * weight + sum / 12.0 * smallerWeight;
    gl_FragColor = vec4(color, 1.0);
}
