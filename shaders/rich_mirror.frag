#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
// Adds the reflections to the picture: what was found where something was found, what the material painted elsewhere.
layout(location = 0) out vec4 outColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); vec4 m = texelFetch(mirrorImage, p, 0);
    if (m.a <= 0.0) discard;
    if (m.a < 0.02) { outColor = vec4(m.rgb, 0.0); return; }
    vec4 r = vec4(0.0);
    if (pc.size.z < 1.5) r = texelFetch(tracedNow, p, 0);
    else { // made at half the size: from the nearest four, those that lie on the same surface
        float z = texelFetch(depthImage, p, 0).r, w = 0.0; vec3 n = unpackDir(texelFetch(surfaceImage, p, 0).xy);
        vec2 at = gl_FragCoord.xy / pc.size.z - 0.5; ivec2 c = ivec2(floor(at)); vec2 f = at - vec2(c);
        for (int i = 0; i < 4; i++) {
            ivec2 o = ivec2(i & 1, i >> 1), q = clamp(c + o, ivec2(0), ivec2(pc.size.xy) - 1), d = min(ivec2((vec2(q) + 0.5) * pc.size.z), lastPixel());
            float k = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) + 1e-3;
            k *= max(1e-3, 1.0 - abs(texelFetch(depthImage, d, 0).r - z) / z * 12.0) * max(1e-3, dot(n, unpackDir(texelFetch(surfaceImage, d, 0).xy)) * 6.0 - 5.0);
            r += texelFetch(tracedNow, q, 0) * k; w += k;
        }
        r /= w;
    }
    r.rgb /= max(1.0 - max(r.r, max(r.g, r.b)) * 0.25, 0.05); // undoes the pressing in rich_settle.frag
    r *= smoothstep(0.02, 0.035, m.a);
    outColor = vec4(m.rgb * (1.0 - clamp(r.a, 0.0, 1.0)) + r.rgb * m.a, 0.0);
}
