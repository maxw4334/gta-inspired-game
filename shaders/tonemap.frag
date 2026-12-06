#version 450
layout(set = 0, binding = 3) uniform sampler2D hdrImage;
layout(push_constant) uniform PC { vec4 params; } pc; // x = exposure, y = vignette, z = time
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}
void main() {
    vec3 hdr = texture(hdrImage, vUV).rgb * pc.params.x;
    // cheap glare: lift very bright pixels' neighbourhood
    vec2 px = 1.0 / vec2(textureSize(hdrImage, 0));
    vec3 glow = vec3(0.0);
    // (each tap clamped: otherwise extremely bright pixels such as lightning leave ghost copies at the tap offsets)
    for (int i = 1; i <= 3; i++) {
        float o = float(i * i) * 2.0;
        float w = 1.0 / float(i * i); // far taps contribute little, so no visible copies
        glow += clamp(texture(hdrImage, vUV + vec2(o, 0) * px).rgb - 1.5, 0.0, 2.0) * w;
        glow += clamp(texture(hdrImage, vUV - vec2(o, 0) * px).rgb - 1.5, 0.0, 2.0) * w;
        glow += clamp(texture(hdrImage, vUV + vec2(0, o) * px).rgb - 1.5, 0.0, 2.0) * w;
        glow += clamp(texture(hdrImage, vUV - vec2(0, o) * px).rgb - 1.5, 0.0, 2.0) * w;
    }
    hdr += glow * 0.03 * pc.params.x;
    vec3 c = aces(hdr);
    // slight warm grade + saturation boost for the tropical look
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, 1.12);
    vec2 d = vUV - 0.5;
    c *= 1.0 - dot(d, d) * pc.params.y;
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    outColor = vec4(c, 1.0);
}
