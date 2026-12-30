#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
layout(set = 1, binding = 24) uniform sampler2D lightRaw;
layout(set = 1, binding = 25) uniform sampler2D lightBefore;
// Bounced light changes slowly over a surface: neighbours on it are shared, and frames laid over each other.
layout(location = 0) out vec4 outColor; // a: frames
float press(vec3 c) { return 1.0 / (1.0 + max(c.r, max(c.g, c.b)) * 0.35); }
void main() {
    ivec2 c = ivec2(gl_FragCoord.xy), last = ivec2(pc.size.xy) - 1, p = min(ivec2(gl_FragCoord.xy * pc.size.z), lastPixel()); outColor = vec4(0.0);
    vec4 mid = texelFetch(lightRaw, c, 0); if (mid.a < 0.5) return;
    float z = texelFetch(depthImage, p, 0).r; vec3 n = unpackDir(texelFetch(surfaceImage, p, 0).xy), here = placeOf(vec2(p) + 0.5, z); float dist = length(here);
    vec3 sum = vec3(0.0), m1 = vec3(0.0), m2 = vec3(0.0); float w = 0.0;
    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
        ivec2 q = clamp(c + ivec2(x, y) * 2 - ivec2(y & 1, x & 1), ivec2(0), last); if (x == 0 && y == 0) q = c;
        vec4 t = texelFetch(lightRaw, q, 0); if (t.a < 0.5) continue;
        ivec2 f = min(ivec2((vec2(q) + 0.5) * pc.size.z), lastPixel()); vec3 there = placeOf(vec2(f) + 0.5, texelFetch(depthImage, f, 0).r);
        float k = max(0.0, 1.0 - abs(dot(there - here, n)) / (0.02 + 0.008 * dist)) * max(0.0, dot(n, unpackDir(texelFetch(surfaceImage, f, 0).xy)) * 6.0 - 5.0) * exp(-0.12 * float(x * x + y * y));
        vec3 v = t.rgb * press(t.rgb); sum += v * k; w += k; m1 += v * k; m2 += v * v * k;
    }
    vec3 now = w > 1e-4 ? sum / w : mid.rgb * press(mid.rgb); m1 = now; vec3 dev = sqrt(max(m2 / max(w, 1e-4) - m1 * m1, vec3(0.0))); float age = 0.0;
    vec2 motion = texelFetch(motionImage, p, 0).xy, from = vUV - motion;
    if (pc.more.x > 0.5 && all(greaterThan(from, vec2(0.0))) && all(lessThan(from, vec2(1.0)))) {
        vec4 old = textureLod(lightBefore, from * pc.how.zw, 0.0);
        if (old.a > 0.5) {
            vec3 o = old.rgb * press(old.rgb), h = clamp(o, m1 - dev * 1.2 - 0.01 * m1, m1 + dev * 1.2 + 0.01 * m1);
            age = min(old.a, 24.0); float far_ = length(h - o) / (length(o) + 0.02); age *= 1.0 - clamp(far_ * 1.5, 0.0, 0.85);
            now = mix(h, now, 1.0 / (age + 1.0));
        }
    }
    outColor = vec4(now / max(1.0 - max(now.r, max(now.g, now.b)) * 0.35, 0.02), age + 1.0);
}
