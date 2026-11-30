// One point light (RenderPipeline::addLight): a soft circle. gl_TexCoord runs -1..1
// across the light's square, gl_Color is its colour * intensity / LightHeadroom.
void main() {
    float d = length(gl_TexCoord[0].xy);
    float falloff = clamp(1.0 - d * d, 0.0, 1.0);
    falloff *= falloff; // smooth all the way to the edge, bright in the middle
    gl_FragColor = vec4(gl_Color.rgb * falloff, 1.0);
}
