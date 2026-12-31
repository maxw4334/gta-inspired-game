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
#ifdef RICH
layout(location = 1) out float outFresh; // added up: how little the last picture is worth here
#endif

const uint MAT_WINDOW = 20u, MAT_SKID = 21u, MAT_PUFF = 22u, MAT_GLOW = 23u;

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
        vec3 refl = skyWithClouds(R);
        if (inInterior(vec3(0.0))) refl = mix(vec3(0.10), vec3(0.34, 0.31, 0.27), smoothstep(-0.1, 0.6, R.y)) / max(g.ambientSky.w, 0.2); // from inside, a pane shows the room
        // buildings and trees around stand between the glass and a low sky
        refl *= mix(0.45, 1.0, smoothstep(0.0, 0.35, R.y));
        float s = pow(max(dot(n, normalize(L + V)), 0.0), 900.0) * 60.0;
        float tint = vColor.a;                       // how dark the glass is
        a = clamp(tint + fres * 0.9, 0.0, 1.0);
        vec3 body = vColor.rgb * (g.ambientSky.rgb * 0.6 + sun * max(dot(n, L), 0.0) * sh * 0.2);
        col = body * tint + refl * fres + sun * s * sh * fres;
        col += pointLightAt(vRel, n) * 0.04;
        if (vParams.z == 1u) { // crazed: cracks run out from the blow with rings between them. uv: metres from it
            float r = length(vUV), px = length(fwidth(vUV)) * 0.8, th = atan(vUV.y, vUV.x) / 6.2832 + 0.5;
            float ray = th * 23.0 + (noise2(vec2(r * 4.0, th * 40.0)) - 0.5) * 0.8;
            float ring = r * 14.0 + (noise2(vec2(floor(ray) * 1.7, r * 2.0)) - 0.5) * 1.6;
            float d1 = abs(fract(ray) - 0.5) * 6.2832 * r / 23.0, d2 = abs(fract(ring) - 0.5) / 14.0;
            float w = 0.0014;
            float c1 = (1.0 - smoothstep(w, w + px, d1)) * min(1.0, w * 1.6 / px + 0.10), c2 = (1.0 - smoothstep(w, w + px, d2)) * min(1.0, w * 1.6 / px + 0.06);
            float crack = max(c1 * (1.0 - smoothstep(0.35, 1.3, r)), c2 * (1.0 - smoothstep(0.15, 0.75, r)) * step(0.35, noise2(vec2(floor(ray) * 3.7, floor(ring) * 5.1))));
            crack = max(crack, (1.0 - smoothstep(0.02, 0.10, r)) * 0.8);
            vec3 white = vec3(0.55) * (g.ambientSky.rgb + sun * 0.35 * sh);
            col = mix(col, white, crack * 0.85); a = max(a, crack * 0.85);
            a = clamp(a + 0.10 * (1.0 - smoothstep(0.2, 0.9, r)), 0.0, 1.0);
        }
        if (length(vRel) < 1.2) { a *= 0.6; col *= 0.6; } // first person: look through it
    } else if (vParams.x == MAT_GLOW) { // light thrown on the road from under a car: only adds. vInst.yz: the car's own share of the patch
        vec2 q = max(abs(vUV) - vInst.yz, 0.0) / (1.0 - vInst.yz);
        float k = max(1.0 - length(q), 0.0);
        float lum = dot(g.ambientSky.rgb + sun * max(L.y, 0.0), vec3(0.33));
        outColor = vec4(vColor.rgb * k * k * vInst.x * (1.0 - smoothstep(60.0, 110.0, length(vRel))) / (1.0 + 2.0 * lum), 0.0);
#ifdef RICH
        outFresh = 0.0;
#endif
        return;
    } else if (vParams.x == MAT_SKID) {
        float across = 1.0 - smoothstep(0.55, 1.0, abs(vUV.x));
        float tread = 0.9 + 0.1 * step(0.5, fract(vUV.x * 2.5 + 0.25));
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
#ifdef RICH
    outFresh = vParams.x == MAT_PUFF ? a * 0.5 : 0.0;
#endif
}
