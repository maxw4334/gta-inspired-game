#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Rain: instanced streaks in a box that wraps around the camera. No vertex buffers.
layout(push_constant) uniform PC {
    vec4 vel;   // xyz fall velocity (m/s), w = intensity
    vec4 box;   // x = box size (m), y = streak exposure time (s)
} pc;
layout(location = 0) out float vAlpha;
layout(location = 1) out vec3 vLight;
layout(location = 2) out float vU;

float h1(float n) { return fract(sin(n) * 43758.5453); }

void main() {
    float id = float(gl_InstanceIndex);
    int corner = gl_VertexIndex; // two triangles: 0 1 2, 2 1 3
    int c = corner < 3 ? corner : (corner == 3 ? 2 : (corner == 4 ? 1 : 3));
    float B = pc.box.x;
    vec3 seed = vec3(h1(id * 1.31 + 0.7), h1(id * 2.17 + 3.1), h1(id * 0.73 + 9.4));
    vec3 vel = pc.vel.xyz * (0.85 + 0.3 * h1(id * 5.3));
    vec3 wp = seed * B + vel * g.camPos.w;
    // box centred a little ahead of the camera so few streaks are wasted behind it
    // (clip w = depth along the view axis, so the last row of viewProj is the forward vector)
    vec3 fwd = normalize(vec3(g.viewProj[0][3], g.viewProj[1][3], g.viewProj[2][3]));
    vec3 ofs = fwd * B * 0.3;
    vec3 rel = mod(wp - g.camPos.xyz - ofs, B) - 0.5 * B + ofs;
    vec3 tail = rel - vel * pc.box.y;
    vec3 axis = normalize(vel);
    vec3 side = normalize(cross(axis, rel + vec3(0.0, 0.001, 0.0))) * 0.009 * (1.0 + length(rel) * 0.05);
    vec3 p = (c == 0 || c == 1) ? rel : tail;
    p += (c == 0 || c == 2) ? -side : side;
    vU = (c == 0 || c == 2) ? -1.0 : 1.0;
    float dist = length(rel);
    vAlpha = pc.vel.w * smoothstep(0.5 * B, 0.3 * B, dist) * smoothstep(0.8, 3.0, dist) * (0.55 + 0.45 * seed.z);
    // lit by the sky, headlights and lightning
    vec3 light = g.ambientSky.rgb * 1.4 + g.sunColor.rgb * g.sunDir.w * 0.15 + lightningLight(rel) * 0.6;
    if (g.headlightPos.w > 0.5) {
        vec3 toP = rel - g.headlightPos.xyz;
        float d = length(toP);
        float cone = smoothstep(g.headlightDir.w, g.headlightDir.w + 0.08, dot(toP / max(d, 0.001), g.headlightDir.xyz));
        light += vec3(1.0, 0.92, 0.8) * cone * 30.0 / (d * d + 4.0);
    }
    vLight = light + vec3(1.0, 0.75, 0.45) * g.worldInfo.w * 0.05;
    gl_Position = g.viewProj * vec4(p, 1.0);
}
