#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "skin.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 1) in vec4 inNormal;   // unorm 10:10:10
layout(location = 2) in vec4 inColor;
layout(location = 3) in uvec4 inJoints;
layout(location = 4) in vec4 inWeights;
layout(location = 5) in uvec4 inParams;  // material, colour slot, style, second colour slot
layout(location = 6) in uint inSkin;

layout(location = 0) out vec3 vRel;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vColor;
layout(location = 3) out vec2 vUV;
layout(location = 4) flat out uvec4 vParams;
layout(location = 5) out vec3 vLocal;
layout(location = 6) flat out vec4 vInst;
layout(location = 7) flat out vec4 vSecond;
layout(location = 8) flat out vec3 vEyes;
layout(location = 9) flat out vec4 vLook;
layout(location = 10) flat out vec4 vOwn;   // brow, lips, age, freckles
layout(location = 11) flat out vec4 vPat;   // pattern, its size, beard, trousers
layout(location = 12) flat out vec4 vExtra; // second hair colour, w: 1 lipstick, 2 inked arms

layout(location = 13) flat out vec4 vHeld;
#ifdef RICH
layout(location = 14) out vec4 vBefore;
#endif

void main() {
    vec4 a, b, c, p;
    vec3 n = inNormal.xyz * 2.0 - 1.0;
    p = vec4(shapeBody(inSkin, inPos, n, inParams.x, inParams.z), 1.0);
    skinMatrix(inSkin, inJoints, inWeights, a, b, c);
    vRel = vec3(dot(a, p), dot(b, p), dot(c, p));
    vNormal = normalize(vec3(dot(a.xyz, n), dot(b.xyz, n), dot(c.xyz, n)));
    vec4 p0 = skins[inSkin].params[0], p1 = skins[inSkin].params[1];
    vColor = vec4(skins[inSkin].palette[inParams.y].rgb, inColor.a);
    vSecond = vec4(skins[inSkin].palette[inParams.w].rgb, p0.y);
    vEyes = skins[inSkin].palette[7].rgb;
    vUV = vec2(0.0);
    vParams = uvec4(inParams.x, 0u, inParams.z, 0u);
    vLocal = inPos;                          // where on the body, for painted detail
    vInst = vec4(0.0, p0.x, p0.z, p0.w);     // -, blink, female, seed
    vLook = p1;
    vOwn = vec4(skins[inSkin].params[3].zw, skins[inSkin].params[5].zw);
    vPat = skins[inSkin].params[6];
    vHeld = skins[inSkin].params[9];
    vExtra = skins[inSkin].params[8];
#ifdef RICH // last frame's bones lie behind this frame's people (renderer.cpp)
    skinMatrix(inSkin + 192u, inJoints, inWeights, a, b, c);
    vBefore = g.reproj * vec4(dot(a, p), dot(b, p), dot(c, p), 1.0);
#endif
    gl_Position = g.viewProj * vec4(vRel, 1.0);
}
