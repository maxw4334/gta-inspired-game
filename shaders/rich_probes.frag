#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_probes.glsl"
// Every probe sends some rays through the blocks of the city each frame and adds what they bring to what it knew.
layout(set = 1, binding = 10) uniform sampler3D blocks;   // colour of what stands there, a: 0 air (world/voxels.h)
layout(set = 1, binding = 11) uniform sampler2D wasPX;
layout(set = 1, binding = 12) uniform sampler2D wasNX;
layout(set = 1, binding = 13) uniform sampler2D wasPY;
layout(set = 1, binding = 14) uniform sampler2D wasNY;
layout(set = 1, binding = 15) uniform sampler2D wasPZ;
layout(set = 1, binding = 16) uniform sampler2D wasNZ;
layout(push_constant) uniform PC { vec4 size; vec4 how; vec4 more; } pc; // how: x frame, y rays, z 1: there is something to build on
layout(location = 0) out vec4 outSide[6];

// Light that the last frame knew to arrive near a place, for the second bounce and all after it.
vec3 before(vec3 rel, vec3 n) {
    if (pc.how.z < 0.5) return openLight(n) * 0.5;
    ivec3 i = ivec3(floor((rel + n * 1.5 - g.probeAt.xyz) / PROBE_GAP + 0.5)) + ivec3(g.probeShift.xyz);
    if (any(lessThan(i, ivec3(0))) || any(greaterThanEqual(i, PROBES))) return openLight(n) * 0.7;
    ivec2 t = probeTexel(i); if (texelFetch(wasPX, t, 0).a < 0.5) return openLight(n) * 0.3;
    return PROBE_READ(wasPX, wasNX, wasPY, wasNY, wasPZ, wasNZ, t, n);
}
vec3 arriving(vec3 rel, vec3 d) {
    vec3 at = (rel - g.voxelAt.xyz) / g.voxelAt.w; ivec3 c = ivec3(floor(at)), dim = textureSize(blocks, 0), dir = ivec3(sign(d));
    vec3 per = 1.0 / max(abs(d), vec3(1e-5)), next = (mix(fract(at), 1.0 - fract(at), greaterThan(d, vec3(0.0)))) * per; int axis = 1; float t = 0.0;
    for (int i = 0; i < 110; i++) {
        if (next.x < next.y && next.x < next.z) { t = next.x; next.x += per.x; c.x += dir.x; axis = 0; }
        else if (next.y < next.z) { t = next.y; next.y += per.y; c.y += dir.y; axis = 1; }
        else { t = next.z; next.z += per.z; c.z += dir.z; axis = 2; }
        if (any(lessThan(c, ivec3(0))) || any(greaterThanEqual(c, dim))) return openRay(d);
        vec4 v = texelFetch(blocks, c, 0); if (v.a < 0.1) continue;
        vec3 n = vec3(0.0); n[axis] = -float(dir[axis]);
        vec3 p = rel + d * t * g.voxelAt.w, world = p + g.camPos.xyz, col = pow(v.rgb, vec3(2.2)); float night = g.worldInfo.w, kept;
        bool front = v.a > 0.5 && v.a < 0.7, glows = v.a < 0.5; if (front) col *= 0.65; // windows are dark by day
        vec3 light = before(p, n); float ndl = dot(n, g.sunDir.xyz);
        if (g.sunDir.w > 0.0 && ndl > 0.0) light += g.sunColor.rgb * g.sunDir.w * ndl * sampleShadow(p, n * 6.0, true) * cloudShade(world);
        if (night > 0.0) light += nightLight(world, n, false, kept) * night;
        light += lightningLight(p) + pointLightAt(p, n);
        return col * light + (glows ? col * night * 1.6 : front ? vec3(1.0, 0.72, 0.42) * 0.05 * night : vec3(0.0));
    }
    return openRay(d);
}
void main() {
    ivec2 px = ivec2(gl_FragCoord.xy); ivec3 i = ivec3(px.x % PROBES.x, px.x / PROBES.x, px.y), old = i + ivec3(g.probeShift.xyz);
    vec3 rel = g.probeAt.xyz + vec3(i) * PROBE_GAP; for (int s = 0; s < 6; s++) outSide[s] = vec4(0.0);
    ivec3 here = ivec3(floor((rel - g.voxelAt.xyz) / g.voxelAt.w));
    if (rel.y + g.camPos.y < terrainHeightAt(rel.xz + g.camPos.xz) + 0.3 || texelFetch(blocks, clamp(here, ivec3(0), textureSize(blocks, 0) - 1), 0).a > 0.1) return; // in the ground or a wall
    bool known = pc.how.z > 0.5 && all(greaterThanEqual(old, ivec3(0))) && all(lessThan(old, PROBES)); ivec2 t = probeTexel(old); float age = known ? texelFetch(wasPX, t, 0).a : 0.0; known = age > 0.5;
    int rays = int(pc.how.y) * (known ? 1 : 3); float seed = hash12(vec2(px) + pc.how.x * 0.37), spin = hash12(vec2(px.yx) + pc.how.x * 0.71) * 6.2831853;
    vec3 side[6] = vec3[](vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));
    for (int k = 0; k < rays; k++) {
        float y = 1.0 - 2.0 * (float(k) + seed) / float(rays), s = sqrt(max(1.0 - y * y, 0.0)), a = spin + float(k) * 2.3999632;
        vec3 d = vec3(cos(a) * s, y, sin(a) * s), L = min(arriving(rel, d), vec3(30.0));
        for (int m = 0; m < 3; m++) side[m * 2 + (d[m] < 0.0 ? 1 : 0)] += L * abs(d[m]);
    }
    float n = min(age, 30.0), k = 1.0 / (n + 1.0), f = 4.0 / float(rays);
    vec3 was[6] = vec3[](texelFetch(wasPX, t, 0).rgb, texelFetch(wasNX, t, 0).rgb, texelFetch(wasPY, t, 0).rgb, texelFetch(wasNY, t, 0).rgb, texelFetch(wasPZ, t, 0).rgb, texelFetch(wasNZ, t, 0).rgb);
    for (int m = 0; m < 6; m++) outSide[m] = vec4(known ? mix(was[m], side[m] * f, k) : side[m] * f, n + 1.0);
}
