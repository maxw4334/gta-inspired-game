#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
// Reflections of what is in the picture: from every shiny spot a ray is walked over the depth image until it goes behind something.
// rgb: what it met, a: how sure that is. Where nothing was found the sky and surroundings painted in by the materials stay.
layout(location = 0) out vec4 outColor;
void main() {
    ivec2 p = min(ivec2(gl_FragCoord.xy * pc.size.z), lastPixel());
    outColor = vec4(0.0);
    float z = texelFetch(depthImage, p, 0).r; if (z <= 0.0) return;
    float strength = texelFetch(mirrorImage, p, 0).a; if (strength < 0.012) return;
    vec4 s = texelFetch(surfaceImage, p, 0);
    vec3 rel = placeOf(vec2(p) + 0.5, z), V = normalize(-rel), n = unpackDir(s.xy); float dist = length(rel);
    float u1 = grain(gl_FragCoord.xy, pc.how.x), u2 = grain(gl_FragCoord.yx + 31.7, pc.how.x), rough = s.z;
    // a rough mirror throws the ray off a little, another way each time; laid over each other they make the blur
    vec3 t = normalize(cross(abs(n.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0), n)), b = cross(n, t);
    float off = rough < 0.05 ? 0.0 : rough * sqrt(u1 * 0.92 / (1.0 - u1 * 0.92)), turn = 6.2831853 * u2;
    vec3 h = normalize(n + (t * cos(turn) + b * sin(turn)) * off), R = reflect(-V, h);
    if (dot(R, n) < 0.02) R = normalize(R + n * (0.04 - dot(R, n)));
    vec3 from = rel + n * (0.015 + dist * 0.0015);
    vec3 ahead = normalize(vec3(g.viewProj[0][3], g.viewProj[1][3], g.viewProj[2][3])); float along = dot(R, ahead), w0 = dot(from, ahead);
    float reach = min(8.0 + dist * 3.0, 400.0); if (along < 0.0) reach = min(reach, (w0 - pc.size.w * 1.5) / -along);
    if (reach <= 0.05) return;
    vec3 a = onScreen(from), e = onScreen(from + R * reach), d = e - a;
    // no further than the edge of the picture
    vec2 lim = mix((g.frame.xy - 1.0 - a.xy) / max(d.xy, vec2(1e-5)), (1.0 - a.xy) / min(d.xy, vec2(-1e-5)), lessThan(d.xy, vec2(0.0)));
    float cut = clamp(min(lim.x, lim.y), 0.0, 1.0); d *= cut; float len = max(abs(d.x), abs(d.y)); if (len < 1.0) return;
    int steps = int(min(pc.how.y, len)); float wander = grain(gl_FragCoord.xy + 11.3, pc.how.x), before = 0.0;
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
                if (sure > 0.0) { outColor = vec4(min(texelFetch(sceneImage, at, 0).rgb + texelFetch(mirrorImage, at, 0).rgb, vec3(40.0)), sure); return; }
            }
        }
        before = k;
    }
}
