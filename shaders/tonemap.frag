#version 450
#extension GL_GOOGLE_include_directive : require
layout(set = 0, binding = 3) uniform sampler2D hdrImage;
// x = exposure, y = vignette strength, z = time, w = flags (bit 0: FXAA, bit 1: bloom)
layout(set = 0, binding = 9) uniform sampler2D bloomImage;
// area: the part of the image in use (xy; the render scale can change without new images) and its last texel centre (zw)
layout(push_constant) uniform PC { vec4 params; vec4 area; vec4 turn; vec4 screen; vec4 sun; } pc;
layout(location = 0) in vec2 vUV;
layout(location = 1) flat in float vSun;
layout(location = 0) out vec4 outColor;

#include "output.glsl"

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// The same picture for a screen that goes brighter than paper: alike in the shadows and middle tones, but what SDR squeezes
// under white is let through, bending towards the screen's peak only near the top. Lamps, neon and the sun keep their colour.
vec3 brightCurve(vec3 x) {
    float top = pc.screen.z / pc.screen.y; // peak, in paper whites
    vec3 y = 1.48 * x * (x * x + 0.00018) / (x * x + 0.00123);
    return y / (1.0 + y / (top * 1.06));
}

// HDR -> display-referred colour (before gamma), the same grade for every tap.
vec3 grade(vec3 hdr) {
    bool bright = pc.screen.x > 0.5;
    vec3 c = bright ? brightCurve(hdr * pc.params.x) : aces(hdr * pc.params.x);
    // slight saturation boost for the tropical look
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return clamp(mix(vec3(l), c, 1.05), 0.0, bright ? pc.screen.z / pc.screen.y : 1.0);
}
vec3 tap(vec2 uv) { return grade(texture(hdrImage, min(uv, pc.area.zw)).rgb); }
float luma(vec3 c) { return dot(sqrt(c), vec3(0.299, 0.587, 0.114)); } // perceptual-ish
// Brightness as it will be seen, near enough to find edges: a one-line curve in place of the full grade.
float quickLuma(vec3 hdr) { float l = dot(hdr, vec3(0.299, 0.587, 0.114)) * pc.params.x * 1.6; return sqrt(l / (l + 0.9)); }
float lumaAt(vec2 uv) { return quickLuma(texture(hdrImage, min(uv, pc.area.zw)).rgb); }

// FXAA (after Lottes' "FXAA 3.11 console" variant): find the local edge direction from a 2x2 luma
// gradient and blend along it. Runs on graded colour so edges are judged as they will be seen.
vec3 fxaa(vec2 uv, vec2 px, vec3 hdrM, vec3 cM) {
    float lNW = lumaAt(uv + vec2(-0.5, -0.5) * px), lNE = lumaAt(uv + vec2(0.5, -0.5) * px);
    float lSW = lumaAt(uv + vec2(-0.5, 0.5) * px), lSE = lumaAt(uv + vec2(0.5, 0.5) * px), lM = quickLuma(hdrM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) return cM; // no edge worth smoothing
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * (1.0 / 8.0), 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * px;
    // blend after grading, so a bright light against a dark wall still gets a smooth edge
    vec3 a = 0.5 * (tap(uv + dir * (1.0 / 3.0 - 0.5)) + tap(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 e0 = tap(uv - dir * 0.5), e1 = tap(uv + dir * 0.5);
    vec3 b = a * 0.5 + 0.25 * (e0 + e1);
    float lb = luma(b), lm = luma(cM), l0 = luma(e0), l1 = luma(e1);
    lMin = min(lm, min(l0, l1)); lMax = max(lm, max(l0, l1));
    return (lb < lMin || lb > lMax) ? a : b;
}

#ifdef RICH
// Brings back what the smoothing over time took: a pixel is pushed away from its neighbours, never past the brightest or darkest of them by much.
vec3 sharpen(vec2 uv, vec2 px, vec3 c, float k) {
    vec3 a = sqrt(max(tap(uv + vec2(0.0, -px.y)), 0.0)), b = sqrt(max(tap(uv + vec2(-px.x, 0.0)), 0.0)), d = sqrt(max(tap(uv + vec2(px.x, 0.0)), 0.0)), e = sqrt(max(tap(uv + vec2(0.0, px.y)), 0.0)), m = sqrt(max(c, 0.0));
    vec3 lo = min(m, min(min(a, b), min(d, e))), hi = max(m, max(max(a, b), max(d, e)));
    vec3 room = min(lo, max(vec3(sqrt(pc.screen.x > 0.5 ? pc.screen.z / pc.screen.y : 1.0)) - hi, 0.0)) / max(hi, vec3(1e-3)); // less where it is already as dark or bright as can be
    vec3 w = sqrt(clamp(room, 0.0, 1.0)) * k;
    vec3 s = m + (m - 0.25 * (a + b + d + e)) * w, slack = (hi - lo) * 0.25 * k;
    s = clamp(s, max(lo - slack, vec3(0.0)), hi + slack);
    return s * s;
}
#endif
void main() {
    vec2 px = 1.0 / vec2(textureSize(hdrImage, 0)), uv = vUV * pc.area.xy;
    int flags = int(pc.params.w + 0.5);
    vec3 hdr = texture(hdrImage, min(uv, pc.area.zw)).rgb, base = grade(hdr), c = base;
    if ((flags & 1) != 0) c = fxaa(uv, px, hdr, base);
#ifdef RICH
    if (pc.screen.w > 0.0) { c = sharpen(uv, px, base, pc.screen.w); }
#endif
    vec3 glare = vec3(0.0);
    if (vSun > 0.002) { // the sun in the lens: a veil over the picture, a bright heart and a few soft rays
        vec2 s = (vUV - pc.sun.xy) * vec2(pc.sun.w, 1.0); float r = length(s), a = atan(s.y, s.x);
        float rays = pow(abs(cos(a * 3.0 + 0.4)), 24.0) * 0.55 + pow(abs(cos(a * 4.0 + 1.3)), 40.0) * 0.35;
        glare = vec3(1.0, 0.90, 0.74) * (vSun / max(pc.params.x, 0.1) * (0.16 * exp(-r * 1.9) + 0.75 * exp(-r * 11.0) + rays * 0.50 * exp(-r * 6.5)));
        c += max(grade(hdr + glare) - base, vec3(0.0));
    }
    if ((flags & 2) != 0) {
        vec3 glow = texture(bloomImage, uv).rgb; // bright parts of the picture, blurred at a quarter of its size
        if (glow.r + glow.g + glow.b > 0.004) {
            c += max(grade(hdr + glare + glow * 0.45) - grade(hdr + glare), vec3(0.0));
        }
    }
    vec2 d = vUV - 0.5;
    c *= 1.0 - dot(d, d) * pc.params.y;
    c = toScreen(c, pc.screen);
    // a grain below what can be seen, so that dark skies shade evenly instead of in steps
    float grain = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    outColor = vec4(c + grain * (pc.screen.x < 0.5 ? 1.0 / 255.0 : pc.screen.x < 1.5 ? 1.0 / 1023.0 : 0.0), 1.0);
}
