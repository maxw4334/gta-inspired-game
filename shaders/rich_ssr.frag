#version 460
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
// Reflections of what is in the picture: from every shiny spot a ray is walked over the depth image until it goes behind something.
// rgb: what it met, a: how sure that is. Where nothing was found the sky and surroundings painted in by the materials stay.
layout(location = 0) out vec4 outColor;
#ifdef RAYS
#define FLOOR_H 3.4
#include "rich_rays.glsl"
#include "rich_probes.glsl"
layout(set = 1, binding = 17) uniform sampler2D probePX;
layout(set = 1, binding = 18) uniform sampler2D probeNX;
layout(set = 1, binding = 19) uniform sampler2D probePY;
layout(set = 1, binding = 20) uniform sampler2D probeNY;
layout(set = 1, binding = 21) uniform sampler2D probePZ;
layout(set = 1, binding = 22) uniform sampler2D probeNZ;
// Colour of something a ray met: a short version of what mesh_body.glsl does.
vec3 shade(vec3 from, vec3 d, Met m) {
    vec3 p = from + d * m.t, world = p + g.camPos.xyz, n = m.n, c = m.col, glow = vec3(0.0); float night = g.worldInfo.w, spec = 0.0, kept;
    if (m.mat.x == 1u && abs(n.y) < 0.5) { // windows in rows
        uint style = m.mat.z; vec4 w = style == 1u ? vec4(1.6, 1.4, 2.1, 1.8) : style == 2u ? vec4(2.2, 2.8, 1.8, 3.2) : style == 3u ? vec4(3.0, 2.0, 4.0, 1.5) : vec4(2.2, 1.7, 3.0, 2.6);
        uint shape = m.mat.w & 3u; vec2 cell = vec2(m.uv.x / w[shape], m.uv.y / FLOOR_H), f = fract(cell), id = floor(cell); float fx = style == 3u ? 0.04 : vec4(0.16, 0.24, 0.09, 0.20)[shape], lo = vec4(0.25, 0.20, 0.30, 0.08)[shape], seed = float(m.mat.w);
        float win = step(fx, f.x) * step(f.x, 1.0 - fx) * step(lo, f.y) * step(f.y, 0.88); if (m.uv.y < 3.6 && style != 3u) win = 0.0;
        c = mix(c, vec3(0.10, 0.14, 0.19), win); spec = win * 0.6; glow = win * step(style == 3u ? 0.66 : 0.72, hash12(id * 1.7 + seed)) * night * mix(vec3(1.0, 0.75, 0.45), vec3(0.75, 0.85, 1.0), hash12(id + 3.1)) * 0.55;
    } else if (m.mat.x == 2u) { c = (0.112 + 0.040 * noise2(world.xz * 0.11)) * vec3(1.0, 0.955, 0.905); } // tarmac gets its colour from the material, not the mesh
    else if (m.mat.x == 5u) glow = m.mat.y == 2u ? c * night * 5.0 : m.mat.y == 3u ? c * m.inst.x * 5.0 : m.mat.y == 4u ? c * m.inst.z * 5.0 : m.mat.y == 1u ? c * 2.0 : vec3(0.0);
    else if (m.mat.x == 9u) glow = c * (0.4 + night * 2.2);
    else if (m.mat.x == 6u) spec = 0.25;
    else if (m.mat.x == 4u) { c = vec3(0.05); spec = 0.6; }
    vec3 light = openLight(n) * 0.8 + oldBounce(n);
    if (g.voxelAt.w > 0.0) { ivec3 i = ivec3(floor((p + n * 2.0 - g.probeAt.xyz) / PROBE_GAP + 0.5)); if (all(greaterThanEqual(i, ivec3(0))) && all(lessThan(i, PROBES))) { ivec2 t = probeTexel(i); if (texelFetch(probePX, t, 0).a > 0.5) light = PROBE_READ(probePX, probeNX, probePY, probeNY, probePZ, probeNZ, t, n); } }
    float ndl = dot(n, g.sunDir.xyz);
    if (g.sunDir.w > 0.0 && ndl > 0.0) light += g.sunColor.rgb * g.sunDir.w * ndl * (length(p) < g.params.z * 0.9 ? sampleShadow(p, n, true) : blocked(p + n * 0.05, g.sunDir.xyz, 0.02, 200.0) ? 0.0 : 1.0) * cloudShade(world);
    if (night > 0.0) light += nightLight(world, n, false, kept) * night;
    vec3 out_ = c * light + glow; if (spec > 0.0) { vec3 r = reflect(d, n); out_ += skyWithClouds(vec3(r.x, max(r.y, 0.02), r.z)) * spec * (0.25 + pow(1.0 - max(dot(n, -d), 0.0), 5.0)); }
    return applyFog(out_, p, normalize(p));
}
#endif

vec4 inPicture(vec3 rel, vec3 n, vec3 R, vec3 from, float dist, float most) {
    vec4 none = vec4(0.0);
    vec3 ahead = normalize(vec3(g.viewProj[0][3], g.viewProj[1][3], g.viewProj[2][3])); float along = dot(R, ahead), w0 = dot(from, ahead);
    float reach = min(8.0 + dist * 3.0, 400.0); if (along < 0.0) reach = min(reach, (w0 - pc.size.w * 1.5) / -along);
    if (reach <= 0.05) return none;
    vec3 a = onScreen(from), e = onScreen(from + R * reach), d = e - a;
    // no further than the edge of the picture
    vec2 lim = mix((g.frame.xy - 1.0 - a.xy) / max(d.xy, vec2(1e-5)), (1.0 - a.xy) / min(d.xy, vec2(-1e-5)), lessThan(d.xy, vec2(0.0)));
    float cut = clamp(min(lim.x, lim.y), 0.0, 1.0); d *= cut; float len = max(abs(d.x), abs(d.y)); if (len < 1.0) return none;
    int steps = int(min(most, len)); float wander = grain(gl_FragCoord.xy + 11.3, pc.how.x), before = 0.0;
    for (int i = 0; i < steps; i++) {
        float k = (float(i) + wander) / float(steps); k = k * mix(k, 1.0, 0.35); // small steps first
        vec3 q = a + d * k; float there = texelFetch(depthImage, ivec2(q.xy), 0).r;
        if (there > q.z) { // behind something: is it just behind, or far?
            float lo = before, hi = k;
            for (int j = 0; j < 6; j++) { float m = 0.5 * (lo + hi); vec3 r = a + d * m; if (texelFetch(depthImage, ivec2(r.xy), 0).r > r.z) hi = m; else lo = m; }
            q = a + d * hi; ivec2 at = ivec2(q.xy); there = texelFetch(depthImage, at, 0).r;
            float gap = pc.size.w / q.z - pc.size.w / max(there, 1e-7), deep = 0.15 + 0.05 * pc.size.w / q.z;
            if (gap >= -0.01 && gap < deep) {
                vec3 hn = unpackDir(texelFetch(surfaceImage, at, 0).xy);
                float sure = smoothstep(0.15, -0.05, dot(hn, R)); // the back of it can't be seen from here
                vec2 edge = min(q.xy, g.frame.xy - q.xy) * g.frame.zw; sure *= smoothstep(0.0, 0.07, min(edge.x, edge.y));
                if (cut >= 1.0) sure *= 1.0 - smoothstep(0.85, 1.0, hi);
                if (sure > 0.0) { return vec4(min(texelFetch(sceneImage, at, 0).rgb + texelFetch(mirrorImage, at, 0).rgb, vec3(40.0)), sure); }
            }
        }
        before = k;
    }
    return none;
}
void main() {
    ivec2 p = min(ivec2(gl_FragCoord.xy * pc.size.z), lastPixel());
    outColor = vec4(0.0);
    float z = texelFetch(depthImage, p, 0).r; if (z <= 0.0) return;
    float strength = texelFetch(mirrorImage, p, 0).a; if (strength < 0.02) return; // rich_mirror.frag fades to what the material painted there
    vec4 s = texelFetch(surfaceImage, p, 0);
    vec3 rel = placeOf(vec2(p) + 0.5, z), V = normalize(-rel), n = unpackDir(s.xy); float dist = length(rel);
    float u1 = grain(gl_FragCoord.xy, pc.how.x), u2 = grain(gl_FragCoord.yx + 31.7, pc.how.x), rough = s.z;
    // a rough mirror throws the ray off a little, another way each time; laid over each other they make the blur
    vec3 t = normalize(cross(abs(n.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0), n)), b = cross(n, t);
    float off = rough < 0.05 ? 0.0 : rough * sqrt(u1 * 0.92 / (1.0 - u1 * 0.92)), turn = 6.2831853 * u2;
    vec3 h = normalize(n + (t * cos(turn) + b * sin(turn)) * off), R = reflect(-V, h);
    if (dot(R, n) < 0.02) R = normalize(R + n * (0.04 - dot(R, n)));
    vec3 from = rel + n * (0.015 + dist * 0.0015);
    vec4 got = pc.how.y > 0.5 ? inPicture(rel, n, R, from, dist, pc.how.y * mix(0.45, 1.0, smoothstep(0.03, 0.25, strength)) * mix(1.0, 0.6, smoothstep(0.1, 0.4, rough))) : vec4(0.0);
#ifdef RAYS // whatever the picture doesn't show: out of it, behind something, or its far side. more.y: how much of this the graphics card has time for
    if (got.a < 0.95 && strength > mix(0.20, 0.03, pc.more.y) && dist < mix(60.0, 220.0, pc.more.y)) {
        Met m = follow(from, R, 0.01, 350.0);
        vec3 c = min(m.any ? shade(from, R, m) : skyWithClouds(vec3(R.x, max(R.y, 0.004), R.z)), vec3(40.0));
        got = vec4(mix(c, got.rgb, got.a), 1.0);
    }
#endif
    outColor = got;
}
