#version 120
// Screen (permanent, from look.json's "post"): simple colour grading.
uniform sampler2D source;
uniform float contrast = 1.0;   // 1 = unchanged
uniform float saturation = 1.0; // 1 = unchanged, 0 = grey
uniform float brightness = 0.0; // added
uniform vec3 tint = vec3(1.0);  // multiplied

void main() {
    vec3 color = texture2D(source, gl_TexCoord[0].xy).rgb;
    float grey = dot(color, vec3(0.299, 0.587, 0.114));
    color = mix(vec3(grey), color, saturation);
    color = (color - 0.5) * contrast + 0.5 + brightness;
    gl_FragColor = vec4(clamp(color * tint, 0.0, 1.0), 1.0);
}
