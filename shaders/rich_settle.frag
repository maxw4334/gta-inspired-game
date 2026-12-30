#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
// Lays this frame's grainy reflections over what the last frames made of them.
layout(location = 0) out vec4 outColor;
float bright(vec3 c) { return max(c.r, max(c.g, c.b)); }
void main() {
    ivec2 c = ivec2(gl_FragCoord.xy), last = ivec2(pc.size.xy) - 1, p = min(ivec2(gl_FragCoord.xy * pc.size.z), lastPixel());
    outColor = vec4(0.0);
    if (texelFetch(mirrorImage, p, 0).a < 0.012) return;
    float z = texelFetch(depthImage, p, 0).r; vec3 n = unpackDir(texelFetch(surfaceImage, p, 0).xy); float rough = texelFetch(surfaceImage, p, 0).z;
    // colours count by how sure they are (premultiplied); neighbours on the same surface help each other out
    vec4 sum = vec4(0.0), m1 = vec4(0.0), m2 = vec4(0.0); float w = 0.0, spread = rough > 0.05 ? 1.0 : 0.5;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        ivec2 q = clamp(c + ivec2(x, y), ivec2(0), last), f = min(ivec2((vec2(q) + 0.5) * pc.size.z), lastPixel());
        vec4 t = texelFetch(tracedImage, q, 0); t.rgb *= t.a;
        t.rgb /= 1.0 + bright(t.rgb) * 0.25; // a single bright spark mustn't light the whole patch
        float zq = texelFetch(depthImage, f, 0).r, k = max(0.0, 1.0 - abs(zq - z) / max(z, 1e-6) * 12.0) * max(0.0, dot(n, unpackDir(texelFetch(surfaceImage, f, 0).xy)) * 8.0 - 7.0) * (x == 0 && y == 0 ? 1.0 : spread);
        sum += t * k; w += k; m1 += t * k; m2 += t * t * k;
    }
    vec4 now = sum / max(w, 1e-4); m1 /= max(w, 1e-4); vec4 dev = sqrt(max(m2 / max(w, 1e-4) - m1 * m1, vec4(0.0)));
    vec2 from = vUV - texelFetch(motionImage, p, 0).xy;
    if (pc.more.x > 0.5 && all(greaterThan(from, vec2(0.0))) && all(lessThan(from, vec2(1.0)))) {
        vec4 old = textureLod(tracedBefore, from * pc.how.zw, 0.0);
        float loose = rough > 0.05 ? 1.8 : 1.1;
        vec4 lo = m1 - dev * loose - 0.004, hi = m1 + dev * loose + 0.004;
        float moved = length(texelFetch(motionImage, p, 0).xy * g.frame.xy);
        now = mix(clamp(old, lo, hi), now, mix(rough > 0.05 ? 0.07 : 0.10, 0.30, clamp(moved * 0.04, 0.0, 1.0)));
    }
    outColor = now;
}
