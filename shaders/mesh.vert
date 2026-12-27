#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "wind.glsl"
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
        rel = windSway(rel, inPos, mat == 7u);
    }
    vRel = rel;
    vColor = vec4(pow(inColor.rgb, vec3(2.2)) * iColor.rgb, inColor.a * iColor.a);
    if ((uint(max(iParams.w, 0.0) + 0.5) & 63u) == 32u) vColor = vec4(mat == 6u && inParams.w == 55u ? iColor.rgb : pow(inColor.rgb, vec3(2.2)), 1.0); // a wheel with painted rims: the rest of it stays as it is
    vUV = inUV;
    vParams = uvec4(mat, inParams.yzw);
    vLocal = inPos;
    vInst = iParams;
    gl_Position = g.viewProj * vec4(rel, 1.0);
}
