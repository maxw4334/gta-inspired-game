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

const uint MAT_WINDOW = 20u, MAT_SKID = 21u, MAT_PUFF = 22u, MAT_GLOW = 23u, MAT_POND = 24u;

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
    } else if (vParams.x == MAT_POND) { // water drawn by hand. uv: meters in from the edge, and its depth in the middle; the normal leans the way it flows
        vec2 flow = vNormal.xz / max(vNormal.y, 0.2) * 4.0, p = world.xz; float t = g.camPos.w, dist = length(vRel), rf = 1.0 - smoothstep(15.0, 150.0, dist), calm = vParams.z == 1u ? 0.45 : vParams.z == 3u ? 0.6 : 0.8;
        vec2 q = p - flow * t; vec2 r1 = vec2(noise2(q * 0.9 + vec2(t * 0.22, t * 0.1)), noise2(q * 0.9 + vec2(-t * 0.15, t * 0.2) + 17.0)) - 0.5, r2 = vec2(noise2(q * 2.9 + t * 0.35), noise2(q * 2.9 - t * 0.3 + 41.0)) - 0.5;
        n = normalize(vec3((r1.x * 0.16 + r2.x * 0.10) * rf * calm, 1.0, (r1.y * 0.16 + r2.y * 0.10) * rf * calm));
        float ground = terrainHeightAt(p), deep = max(world.y - ground, 0.0), in_ = vUV.x;
        vec3 shallow, mid, far_; float clear_; // what it is like a hand deep, waist deep and over one's head, and how soon the bottom is gone
        if (vParams.z == 0u) { shallow = vec3(0.30, 0.65, 0.60); mid = vec3(0.02, 0.32, 0.42); far_ = vec3(0.01, 0.07, 0.16); clear_ = 1.6; }
        else if (vParams.z == 1u) { shallow = vec3(0.19, 0.16, 0.070); mid = vec3(0.085, 0.080, 0.035); far_ = vec3(0.022, 0.026, 0.016); clear_ = 0.75; }
        else if (vParams.z == 2u) { shallow = vec3(0.19, 0.23, 0.15); mid = vec3(0.085, 0.13, 0.095); far_ = vec3(0.03, 0.055, 0.045); clear_ = 0.55; }
        else { shallow = vec3(0.36, 0.72, 0.74); mid = vec3(0.10, 0.50, 0.60); far_ = vec3(0.03, 0.28, 0.42); clear_ = 3.5; }
        vec3 body = mix(mix(shallow, mid, smoothstep(0.0, 1.4, deep)), far_, smoothstep(1.2, 5.0, deep));
        float sh = sampleShadow(vRel, vec3(0.0, 1.0, 0.0)) * cloudShade(world), day = g.sunDir.w * max(L.y, 0.0) * sh; vec3 light = g.ambientSky.rgb * 0.9 + g.sunColor.rgb * day * 0.25 + vec3(0.02, 0.03, 0.05) * g.moonDir.w + pointLightAt(vRel, n) * 0.3;
        float fres = 0.02 + 0.98 * pow(1.0 - max(dot(n, V), 0.0), 5.0); vec3 R = reflect(-V, n); R.y = abs(R.y); vec3 refl = skyWithClouds(R) * mix(0.35, 1.0, smoothstep(0.0, 0.30, R.y));
        float sheen = L.y <= 0.0 ? 0.0 : pow(clamp(dot(n, normalize(L + V)), 0.01, 1.0), mix(90.0, 420.0, rf)) * mix(0.10, 9.0, rf * rf) * g.sunDir.w * sh;
        float edge = smoothstep(0.0, 1.1, in_ + (noise2(p * 1.7) - 0.5) * 0.5) * smoothstep(0.0, 0.10, deep); // thins out over the last step to the bank
        a = clamp(1.0 - exp(-deep / clear_), 0.0, 1.0); if (world.y > g.worldInfo.z + 0.05) a = max(a, 1.0 - smoothstep(g.worldInfo.z - 0.02, g.worldInfo.z + 0.12, ground)); // dug below the sea: that must not show through
        a = mix(a, 1.0, fres) * edge; col = (body * light * (1.0 - fres) + refl * fres) * a + g.sunColor.rgb * sheen * edge;
        float speed = min(abs(flow.x) + abs(flow.y), 1.5), reach = 0.9 + speed * 0.5; // a little foam where it licks the bank
        if (in_ < reach) { float lace = clamp((noise2(q * 2.1) * 0.6 + noise2(q * 5.3) * 0.4 - 0.5) * 4.5, 0.0, 1.0) * clamp(1.0 - in_ / reach, 0.0, 1.0) * (vParams.z == 0u ? 0.55 : 0.10 + 0.25 * speed) * edge; col = mix(col, light * 0.9, lace); a = max(a, lace); }
        float damp = (1.0 - edge) * smoothstep(-0.2, 0.5, in_) * 0.35; a = max(a, damp); // and dark wet ground behind it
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
