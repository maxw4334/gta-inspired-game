#version 450
layout(set = 0, binding = 3) uniform sampler2D hdrImage;
// x = exposure, y = vignette strength, z = time, w = flags (bit 0: FXAA, bit 1: bloom)
layout(push_constant) uniform PC { vec4 params; } pc;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// HDR -> display-referred colour (before gamma), the same grade for every tap.
vec3 grade(vec3 hdr) {
    vec3 c = aces(hdr * pc.params.x);
    // slight saturation boost for the tropical look
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return clamp(mix(vec3(l), c, 1.12), 0.0, 1.0);
}
vec3 tap(vec2 uv) { return grade(texture(hdrImage, uv).rgb); }
float luma(vec3 c) { return dot(sqrt(c), vec3(0.299, 0.587, 0.114)); } // perceptual-ish

// FXAA (after Lottes' "FXAA 3.11 console" variant): find the local edge direction from a 2x2 luma
// gradient and blend along it. Runs on graded colour so edges are judged as they will be seen.
vec3 fxaa(vec2 uv, vec2 px, vec3 cM) {
    vec3 cNW = tap(uv + vec2(-0.5, -0.5) * px), cNE = tap(uv + vec2(0.5, -0.5) * px);
    vec3 cSW = tap(uv + vec2(-0.5, 0.5) * px), cSE = tap(uv + vec2(0.5, 0.5) * px);
    float lNW = luma(cNW), lNE = luma(cNE), lSW = luma(cSW), lSE = luma(cSE), lM = luma(cM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) return cM; // no edge worth smoothing
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * (1.0 / 8.0), 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * px;
    vec3 a = 0.5 * (tap(uv + dir * (1.0 / 3.0 - 0.5)) + tap(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 b = a * 0.5 + 0.25 * (tap(uv - dir * 0.5) + tap(uv + dir * 0.5));
    float lb = luma(b);
    return (lb < lMin || lb > lMax) ? a : b;
}

void main() {
    vec2 px = 1.0 / vec2(textureSize(hdrImage, 0));
    int flags = int(pc.params.w + 0.5);
    vec3 c = tap(vUV);
    if ((flags & 1) != 0) c = fxaa(vUV, px, c);
    if ((flags & 2) != 0) {
        // cheap glare: lift very bright pixels' neighbourhood
        // (each tap clamped: otherwise extremely bright pixels such as lightning leave ghost copies at the tap offsets)
        // Taps spread evenly over a disc (sunflower pattern), turned a little differently on each pixel, so a small bright
        // lamp gives a soft round halo instead of copies of itself.
        vec3 glow = vec3(0.0);
        float turn = 6.2832 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        float radius = 0.026 * float(textureSize(hdrImage, 0).y);
        for (int i = 0; i < 20; i++) {
            float r = (float(i) + 0.5) / 20.0, a = float(i) * 2.39996 + turn;
            glow += clamp(texture(hdrImage, vUV + vec2(cos(a), sin(a)) * r * radius * px).rgb - 1.5, 0.0, 2.0) * (1.0 - r);
        }
        // glow was added before tonemapping before; approximate that by grading the lifted value
        vec3 lifted = texture(hdrImage, vUV).rgb + glow * 0.03;
        c += max(grade(lifted) - tap(vUV), vec3(0.0));
    }
    vec2 d = vUV - 0.5;
    c *= 1.0 - dot(d, d) * pc.params.y;
    c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    outColor = vec4(c, 1.0);
}
