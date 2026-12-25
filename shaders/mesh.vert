#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec4 inNormal;   // snorm8
layout(location = 2) in vec4 inColor;    // unorm8
layout(location = 3) in vec2 inUV;
layout(location = 4) in uvec4 inParams;  // material, emissive, style, seed
layout(location = 5) in vec4 iRow0;
layout(location = 6) in vec4 iRow1;
layout(location = 7) in vec4 iRow2;
layout(location = 8) in vec4 iColor;
layout(location = 9) in vec4 iParams;   // x = emissive add, y = material override (+1), z = night-lights flag

layout(location = 0) out vec3 vRel;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec2 vUV;
layout(location = 4) flat out uvec4 vParams;
layout(location = 5) out vec3 vLocal;
layout(location = 6) flat out vec4 vInst;

void main() {
    vec4 p = vec4(inPos, 1.0);
    vec3 rel = vec3(dot(iRow0, p), dot(iRow1, p), dot(iRow2, p));
    mat3 rot = mat3(iRow0.x, iRow1.x, iRow2.x, iRow0.y, iRow1.y, iRow2.y, iRow0.z, iRow1.z, iRow2.z);
    vNormal = normalize(rot * inNormal.xyz);
    // Material tag from the vertex (or the instance override). Read from the inputs: the vParams output is
    // only written further down, and reading an output before writing it is undefined (on NVIDIA it wiped out
    // every mesh in 0.2.0).
    uint mat = iParams.y > 0.5 ? uint(iParams.y - 1.0) : inParams.x;
    // Wind: palms (trunk vertices tagged style 7) and foliage lean and sway, more with height above the ground.
    if (mat == 7u && inParams.z == 2u) { // grass: the tips shiver
        vec2 w = rel.xz + g.camPos.xz; float ws = length(g.wind.xy), t = g.camPos.w;
        rel.xz += g.wind.xy * inUV.y * (0.0045 + 0.0035 * sin(t * (1.6 + ws * 0.10) + dot(w, vec2(0.9, 0.7))) + 0.0015 * sin(t * 5.1 + dot(w, vec2(4.0, 3.0))));
    } else if (mat == 7u || (mat == 0u && inParams.z == 7u)) {
        vec3 w = rel + g.camPos.xyz;
        float h = max(w.y - max(terrainHeightAt(w.xz), g.worldInfo.z), 0.0);
        float ws = length(g.wind.xy);
        if (ws > 0.1 && h > 0.5) {
            vec2 wd = g.wind.xy / ws;
            float phase = dot(w.xz, vec2(0.031, 0.047));
            float t = g.camPos.w;
            float bend = h * h * 0.0032 * min(ws / 10.0, 2.0);
            // slow trunk sway (~0.1-0.15 Hz) with a gentle secondary gust term
            float sway = 0.8 + 0.2 * sin(t * (0.7 + ws * 0.02) + phase) + 0.06 * sin(t * 1.6 + phase * 2.3);
            rel.xz += wd * bend * sway;
            rel.y -= bend * bend * 0.08;
            if (mat == 7u) { // fronds flutter
                // coherent per-frond motion: phase varies smoothly along the frond, not per vertex
                float fp = phase * 7.0 + dot(inPos.xz, vec2(0.35, 0.27));
                float f = sin(t * (2.2 + ws * 0.06) + fp) * 0.008 * min(ws, 18.0) * min(h * 0.1, 1.0);
                rel += vec3(-wd.y, 0.6, wd.x) * f;
            }
        }
    }
    vRel = rel;
    vColor = vec4(pow(inColor.rgb, vec3(2.2)) * iColor.rgb, inColor.a * iColor.a);
    vUV = inUV;
    vParams = uvec4(mat, inParams.yzw);
    vLocal = inPos;
    vInst = iParams;
    gl_Position = g.viewProj * vec4(rel, 1.0);
}
