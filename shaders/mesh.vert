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
    vRel = rel;
    vColor = vec4(pow(inColor.rgb, vec3(2.2)) * iColor.rgb, inColor.a * iColor.a);
    vUV = inUV;
    vParams = inParams;
    if (iParams.y > 0.5) vParams.x = uint(iParams.y - 1.0);
    vLocal = inPos;
    vInst = iParams;
    gl_Position = g.viewProj * vec4(rel, 1.0);
}
