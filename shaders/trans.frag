#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// See-through things drawn after everything solid: window glass, tyre marks, smoke and fire.
// Output is premultiplied: rgb is light added, a is how much of what's behind is hidden.
layout(location = 0) in vec3 vRel;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vColor;
layout(location = 3) in vec2 vUV;
layout(location = 4) flat in uvec4 vParams;
layout(location = 5) in vec3 vLocal;
layout(location = 6) flat in vec4 vInst;
layout(location = 0) out vec4 outColor;

const uint MAT_WINDOW = 20u, MAT_SKID = 21u, MAT_PUFF = 22u;

void main() {
    vec3 V = normalize(-vRel);
    vec3 n = normalize(vNormal);
    vec3 L = g.sunDir.xyz;
    vec3 world = vRel + g.camPos.xyz;
    float cover = weatherAt(world.xz).r;
    vec3 sun = g.sunColor.rgb * g.sunDir.w * (1.0 - 0.8 * cover);
    vec3 col; float a;
    if (vParams.x == MAT_WINDOW) {
        if (!gl_FrontFacing) n = -n;
        float c = max(dot(n, V), 0.0);
        float fres = 0.05 + 0.95 * pow(1.0 - c, 5.0);
        float sh = sampleShadow(vRel, n);
        vec3 R = reflect(-V, n);
        vec3 refl = skyColor(R, false);
        // buildings and trees around stand between the glass and a low sky
        refl *= mix(0.45, 1.0, smoothstep(0.0, 0.35, R.y));
        float s = pow(max(dot(n, normalize(L + V)), 0.0), 900.0) * 60.0;
        float tint = vColor.a;                       // how dark the glass is
        a = clamp(tint + fres * 0.9, 0.0, 1.0);
        vec3 body = vColor.rgb * (g.ambientSky.rgb * 0.6 + sun * max(dot(n, L), 0.0) * sh * 0.2);
        col = body * tint + refl * fres + sun * s * sh * fres;
        col += pointLightAt(vRel, n) * 0.04;
        if (length(vRel) < 1.2) { a *= 0.6; col *= 0.6; } // first person: look through it
    } else if (vParams.x == MAT_SKID) {
        float across = 1.0 - smoothstep(0.55, 1.0, abs(vUV.x));
        float tread = 0.8 + 0.2 * step(0.5, fract(vUV.x * 2.5 + 0.25));
        a = vColor.a * across * tread * (0.8 + 0.4 * noise2(world.xz * 9.0));
        a *= 1.0 - smoothstep(60.0, 110.0, length(vRel));
        col = vec3(0.012) * a * (g.ambientSky.rgb + sun);
    } else {
        float d = length(vUV);
        if (d >= 1.0) discard;
        float seed = vInst.w;
        // lumpy edge that drifts as the puff turns over
        float t = g.camPos.w * 0.35 + seed * 13.0;
        vec2 q = vUV * 1.6 + vec2(seed * 37.0, seed * 71.0);
        float lump = noise2(q + t * 0.4) * 0.6 + noise2(q * 2.3 - t * 0.6) * 0.4;
        float body = smoothstep(1.0, 0.25, d + (lump - 0.5) * 0.75);
        a = clamp(vColor.a * body, 0.0, 1.0);
        // lit like a soft ball, thicker toward its middle
        vec3 up = normalize(vNormal);
        vec3 right = normalize(cross(vec3(0, 1, 0), up) + vec3(1e-4, 0, 0));
        vec3 top = cross(up, right);
        vec3 bn = normalize(up * sqrt(max(1.0 - d * d, 0.0)) + right * vUV.x + top * vUV.y);
        float wrap = clamp(dot(bn, L) * 0.5 + 0.5, 0.0, 1.0);
        vec3 light = sun * (0.12 + 0.55 * wrap) + mix(g.ambientGround.rgb, g.ambientSky.rgb, bn.y * 0.5 + 0.5) + pointLightAt(vRel, bn) * 0.6;
        col = vColor.rgb * light * (0.75 + 0.5 * lump) * a;
        // burning: the glow is light, so it adds without hiding much
        float hot = vInst.x;
        col += vColor.rgb * hot * body * body * vColor.a;
        a *= hot > 0.0 ? 0.45 : 1.0;
        a *= smoothstep(0.2, 1.2, length(vRel));
    }
    // fog, premultiplied
    vec3 f = applyFog(a > 0.001 ? col / a : vec3(0.0), vRel, -V);
    outColor = vec4(mix(col, f * a, step(0.001, a) * (vParams.x == MAT_PUFF && vInst.x > 0.0 ? 0.0 : 1.0)), a);
}
