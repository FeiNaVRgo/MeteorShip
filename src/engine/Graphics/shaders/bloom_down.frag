// Bloom, down pass: averages 5 taps of a twice-as-large source (dual-filter blur).
// Bilinear filtering makes each corner tap the average of 4 texels.
uniform sampler2D source;
uniform vec2 texel; // 1 / source size

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec3 sum = texture2D(source, uv).rgb * 4.0;
    sum += texture2D(source, uv + vec2(-texel.x, -texel.y)).rgb;
    sum += texture2D(source, uv + vec2( texel.x, -texel.y)).rgb;
    sum += texture2D(source, uv + vec2(-texel.x,  texel.y)).rgb;
    sum += texture2D(source, uv + vec2( texel.x,  texel.y)).rgb;
    gl_FragColor = vec4(sum / 8.0, 1.0);
}
