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

#ifdef RICH // where it was in the last frame, seen from where the camera is now
layout(location = 10) in vec4 iWas0;
layout(location = 11) in vec4 iWas1;
layout(location = 12) in vec4 iWas2;
layout(location = 14) out vec4 vBefore;
#endif
layout(location = 0) out vec3 vRel;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec2 vUV;
layout(location = 4) flat out uvec4 vParams;
layout(location = 5) out vec3 vLocal;
layout(location = 6) flat out vec4 vInst;

// The inside of a car, as the garage left it (CarInterior in vehicle.h; colours as in game_garage.cpp).
const vec3 HIDE[12] = vec3[](vec3(0.075,0.075,0.080), vec3(0.20,0.205,0.215), vec3(0.47,0.47,0.46), vec3(0.86,0.83,0.76), vec3(0.70,0.55,0.38), vec3(0.56,0.31,0.15), vec3(0.27,0.17,0.11), vec3(0.33,0.07,0.09), vec3(0.68,0.10,0.09), vec3(0.11,0.16,0.31), vec3(0.10,0.24,0.17), vec3(0.88,0.42,0.12));
const vec3 THREAD[8] = vec3[](vec3(0.08), vec3(0.92), vec3(0.55), vec3(0.82,0.12,0.10), vec3(0.95,0.50,0.10), vec3(0.96,0.82,0.15), vec3(0.16,0.42,0.92), vec3(0.25,0.78,0.32));
const vec3 TRIMS[6] = vec3[](vec3(0.17,0.175,0.19), vec3(0.42,0.24,0.12), vec3(0.62,0.44,0.25), vec3(0.62,0.63,0.65), vec3(0.03,0.03,0.035), vec3(0.62,0.09,0.09));
const uint GRAIN[6] = uint[](7u, 4u, 4u, 5u, 12u, 7u); // carbon, walnut, ash, aluminium, piano black, red carbon

vec2 shiver(vec2 w, float tip, float t) {
    float ws = length(g.wind.xy);
    return g.wind.xy * tip * (0.0045 + 0.0035 * sin(t * (1.6 + ws * 0.10) + dot(w, vec2(0.9, 0.7))) + 0.0015 * sin(t * 5.1 + dot(w, vec2(4.0, 3.0))));
}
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
#ifdef RICH
    vec3 was = vec3(dot(iWas0, p), dot(iWas1, p), dot(iWas2, p));
#endif
    if (mat == 7u && inParams.z == 2u) { // grass: the tips shiver
        vec2 w = rel.xz + g.camPos.xz;
#ifdef RICH
        was.xz += shiver(w, inUV.y, g.jitter.w);
#endif
        rel.xz += shiver(w, inUV.y, g.camPos.w);
    } else if (mat == 7u || (mat == 0u && inParams.z == 7u)) {
#ifdef RICH
        was = windSwayAt(was, inPos, mat == 7u, g.jitter.w);
#endif
        rel = windSway(rel, inPos, mat == 7u);
    }
#ifdef RICH
    vBefore = g.reproj * vec4(was, 1.0);
#endif
    vRel = rel;
    vColor = vec4(pow(inColor.rgb, vec3(2.2)) * iColor.rgb, inColor.a * iColor.a);
    if ((uint(max(iParams.w, 0.0) + 0.5) & 63u) == 32u) vColor = vec4(mat == 6u && inParams.w == 55u ? iColor.rgb : pow(inColor.rgb, vec3(2.2)), 1.0); // a wheel with painted rims: the rest of it stays as it is
    vUV = inUV;
    vParams = uvec4(mat, inParams.yzw);
    vLocal = inPos;
    if (mat == 0u && inParams.y != 0u && (inParams.z == 78u || inParams.z == 77u)) {
        uint sel = uint(max(iParams.z, 0.0) + 0.5), role = inParams.y & 7u, hide = sel >> 1 & 7u, grain = inParams.w, c = 0u;
        if (role == 1u || role == 2u) {
            c = role == 1u ? sel >> 4 & 15u : sel >> 8 & 15u;
            if (hide == 1u) grain = 1u; else if (hide == 2u) grain = 2u; else if (hide == 3u) grain = 9u;
            else if (hide >= 4u) grain = role == 1u ? 2u : hide + 6u; // quilting and holes are for the middle; the sides stay plain leather
            if (c != 0u) vColor.rgb = pow(HIDE[min(c, 12u) - 1u], vec3(2.2)) * iColor.rgb;
            vUV = (inParams.y & 32u) != 0u ? vec2(inPos.z, inPos.y) : vec2(inPos.x, inPos.y + inPos.z);
        } else if (role == 3u) { c = sel >> 12 & 15u; if (c != 0u) vColor.rgb = pow(THREAD[min(c, 8u) - 1u], vec3(2.2)) * iColor.rgb; }
        else if (role == 4u) { c = sel >> 16 & 7u; if (c != 0u) { vColor.rgb = pow(TRIMS[min(c, 6u) - 1u], vec3(2.2)) * iColor.rgb; grain = GRAIN[min(c, 6u) - 1u]; } }
        if (inParams.z == 78u) vParams.w = grain;
        uint shape = inParams.y & 24u; // the front seat that is not in this car
        if (shape != 0u && (shape == 16u) != ((sel & 1u) != 0u)) rel = vec3(0.0);
        vRel = rel;
    }
    vInst = iParams;
    gl_Position = g.viewProj * vec4(rel, 1.0);
}
