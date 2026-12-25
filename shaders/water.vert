#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "waves.glsl"
layout(location = 0) in vec2 inPos; // camera-centred grid, metres
layout(push_constant) uniform PC { vec4 center; } pc; // xz = snapped world centre minus camera (camera-relative), w = unused
layout(location = 0) out vec3 vRel;
layout(location = 1) out vec3 vWorld;
layout(location = 2) out float vFade;
void main() {
    vec2 rel2 = inPos + pc.center.xz;
    vec2 worldXZ = rel2 + g.camPos.xz;
    float dist = length(rel2);
    float fade = 1.0 - smoothstep(150.0, 600.0, dist);
    vec3 disp = gerstner(worldXZ, g.camPos.w) * fade * g.strike.w; // sea state follows the wind
    // calm the water near shore (and inside the bay a little)
    float depth = g.worldInfo.z - terrainHeightAt(worldXZ);
    disp *= clamp(depth / 6.0, 0.15, 1.0);
    vec3 rel = vec3(rel2.x + disp.x, g.worldInfo.z + disp.y - g.camPos.y, rel2.y + disp.z);
    vRel = rel;
    vWorld = rel + g.camPos.xyz;
    vFade = fade * clamp(depth / 6.0, 0.15, 1.0) * g.strike.w;
    gl_Position = g.viewProj * vec4(rel, 1.0);
}
