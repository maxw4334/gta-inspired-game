#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
#include "rich_probes.glsl"
// The light that has bounced, for every pixel: from the probes, and from what is close by and in the picture along short rays.
layout(set = 1, binding = 17) uniform sampler2D probePX;
layout(set = 1, binding = 18) uniform sampler2D probeNX;
layout(set = 1, binding = 19) uniform sampler2D probePY;
layout(set = 1, binding = 20) uniform sampler2D probeNY;
layout(set = 1, binding = 21) uniform sampler2D probePZ;
layout(set = 1, binding = 22) uniform sampler2D probeNZ;
layout(set = 1, binding = 23) uniform sampler2D baseImage;
layout(location = 0) out vec4 outColor;
vec3 fromProbes(vec3 rel, vec3 n) {
    vec3 at = (rel + n * 1.6 - g.probeAt.xyz) / PROBE_GAP; ivec3 c = ivec3(floor(at)); vec3 f = at - vec3(c);
    vec3 edge = min(at, vec3(PROBES - 1) - at); float inside = clamp(min(min(edge.x, edge.z), edge.y * 2.0) * 0.4, 0.0, 1.0);
    vec3 open_ = openLight(n) + oldBounce(n); if (inside <= 0.0) return open_;
    vec3 sum = vec3(0.0); float w = 0.0;
    for (int i = 0; i < 8; i++) {
        ivec3 o = ivec3(i & 1, i >> 1 & 1, i >> 2), q = clamp(c + o, ivec3(0), PROBES - 1); ivec2 t = probeTexel(q);
        if (texelFetch(probePX, t, 0).a < 0.5) continue;
        vec3 way = g.probeAt.xyz + vec3(q) * PROBE_GAP - rel, m = mix(1.0 - f, f, vec3(o)); float side = dot(n, normalize(way)) * 0.5 + 0.5;
        float s = (m.x * m.y * m.z + 1e-3) * (side * side + 0.03); // a probe behind the wall knows little of this side
        sum += s * PROBE_READ(probePX, probeNX, probePY, probeNY, probePZ, probeNZ, t, n); w += s;
    }
    return w > 1e-4 ? mix(open_, sum / w, inside) : open_;
}
void main() {
    ivec2 p = min(ivec2(gl_FragCoord.xy * pc.size.z), lastPixel()); outColor = vec4(0.0);
    if (texelFetch(baseImage, p, 0).a < 0.5) return;
    float z = texelFetch(depthImage, p, 0).r; vec3 rel = placeOf(vec2(p) + 0.5, z), n = unpackDir(texelFetch(surfaceImage, p, 0).xy); float dist = length(rel);
    vec3 E = fromProbes(rel, n);
    int rays = int(pc.how.y); float near_ = 1.0 - smoothstep(60.0, 90.0, dist); vec3 sum = vec3(0.0); float met = 0.0;
    if (near_ > 0.0) for (int r = 0; r < rays; r++) {
        float u = grain(gl_FragCoord.xy + float(r) * 17.0, pc.how.x), v = grain(gl_FragCoord.yx + 41.3 + float(r) * 29.0, pc.how.x), a = 6.2831853 * v;
        vec3 t = normalize(cross(abs(n.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0), n)), b = cross(n, t), d = normalize((t * cos(a) + b * sin(a)) * sqrt(u) + n * sqrt(max(1.0 - u, 0.0)));
        vec3 from = rel + n * (0.02 + dist * 0.002); float reach = min(1.5 + dist * 0.12, 7.0);
        vec3 ahead = normalize(vec3(g.viewProj[0][3], g.viewProj[1][3], g.viewProj[2][3])); float w0 = dot(from, ahead), along = dot(d, ahead);
        if (along < 0.0) reach = min(reach, (w0 - pc.size.w * 1.5) / -along);
        vec3 A = onScreen(from), D = onScreen(from + d * reach) - A; float wander = grain(gl_FragCoord.xy + 7.7 + float(r) * 5.0, pc.how.x);
        const int STEPS = 9;
        for (int i = 0; i < STEPS; i++) {
            float k = (float(i) + wander) / float(STEPS); k *= k; vec3 q = A + D * k; ivec2 at = ivec2(q.xy);
            if (any(lessThan(q.xy, vec2(0.0))) || any(greaterThanEqual(q.xy, g.frame.xy))) break;
            float there = texelFetch(depthImage, at, 0).r; if (there <= q.z) continue;
            float gap = pc.size.w / q.z - pc.size.w / there; if (gap > 0.35 + reach * 0.12 || gap < 0.004 * dist) continue;
            vec4 base = texelFetch(baseImage, at, 0); vec3 hn = unpackDir(texelFetch(surfaceImage, at, 0).xy);
            vec3 L = dot(hn, d) < 0.05 ? texelFetch(sceneImage, at, 0).rgb + base.rgb * base.rgb * E : E * 0.15; // the back of something: it only stands in the way
            sum += min(L, vec3(20.0)); met += 1.0; break;
        }
    }
    met /= max(float(rays), 1.0); sum /= max(float(rays), 1.0);
    outColor = vec4(mix(E, E * (1.0 - met) + sum, near_), 1.0);
}
