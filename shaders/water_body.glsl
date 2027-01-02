#include "common.glsl"
#include "waves.glsl"
layout(location = 0) in vec3 vRel;
layout(location = 1) in vec3 vWorld;
layout(location = 2) in float vFade;
layout(location = 0) out vec4 outColor;
#ifdef RICH
layout(location = 1) out vec2 outMotion;
layout(location = 2) out vec4 outSurface;
layout(location = 4) out vec4 outBase;    // root of the colour that bounced light falls on, a = 1: there is any
layout(location = 3) out vec4 outMirror;
#endif
void main() {
#ifdef TUNNEL_CUT // the open ramps down to the tunnel are dry; only used near them, since discard costs phones a lot
    if (tunnelIn(vRel) >= 0.0 && tunnelIn(vRel) < g.tunnelInfo.y + 29.0) discard;
#endif
    float t = g.camPos.w;
    vec2 p = vWorld.xz;
    vec3 n = gerstnerNormal(p, t, vFade);
    // small ripples
    float dist = length(vRel);
    float rf = 1.0 - smoothstep(60.0, 400.0, dist);
    vec2 r1 = vec2(noise2(p * 0.9 + vec2(t * 0.6, t * 0.2)), noise2(p * 0.9 + vec2(-t * 0.3, t * 0.5) + 17.0));
    vec2 r2 = vec2(noise2(p * 2.7 + vec2(t * 0.9, -t * 0.4)), noise2(p * 2.7 + vec2(t * 0.2, t * 0.8) + 41.0));
    n = normalize(n + vec3((r1.x - 0.5) * 0.25 + (r2.x - 0.5) * 0.15, 0.0, (r1.y - 0.5) * 0.25 + (r2.y - 0.5) * 0.15) * rf);

    float terrainH = terrainHeightAt(p);
    float depth = max(g.worldInfo.z - terrainH, 0.0);
    vec3 V = normalize(-vRel);
    // Depth-based absorption: turquoise shallows, deep blue offshore.
    vec3 deep = vec3(0.01, 0.07, 0.16);
    vec3 mid = vec3(0.02, 0.32, 0.42);
    vec3 shallow = vec3(0.30, 0.65, 0.60);
    vec3 water = mix(shallow, mid, smoothstep(0.0, 3.5, depth));
    water = mix(water, deep, smoothstep(3.0, 22.0, depth));
    // The marsh in the west: brown, still, hardly ankle deep over wide flats. No surf on it.
    float marsh = (1.0 - smoothstep(-960.0, -820.0, p.x)) * (1.0 - smoothstep(300.0, 420.0, p.y)) * (1.0 - smoothstep(1.2, 4.0, depth));
    water = mix(water, mix(vec3(0.17, 0.155, 0.075), vec3(0.055, 0.060, 0.032), smoothstep(0.0, 1.3, depth)), marsh);
    n = normalize(mix(n, vec3(0.0, 1.0, 0.0), marsh * 0.75));
    // lighting of the water body
    float daylight = g.sunDir.w * max(g.sunDir.y, 0.0);
    vec3 bodyLight = g.ambientSky.rgb * 0.9 + g.sunColor.rgb * daylight * 0.25 + vec3(0.02, 0.03, 0.05) * g.moonDir.w;
    // weather: cloud shadows on the water, rain dimpling the surface, lightning
    vec4 wx = weatherAt(p);
    float sunVis = cloudShade(vWorld);
    daylight *= sunVis;
    bodyLight = g.ambientSky.rgb * 0.9 + g.sunColor.rgb * daylight * 0.25 + vec3(0.02, 0.03, 0.05) * g.moonDir.w;
    if (wx.g > 0.02) {
        vec2 rr = vec2(noise2(p * 5.0 + t * 4.0), noise2(p * 5.0 - t * 3.3 + 9.0)) - 0.5;
        n = normalize(n + vec3(rr.x, 0.0, rr.y) * wx.g * 0.35 * rf);
    }
    bodyLight += lightningLight(vRel) * 0.5 + pointLightAt(vRel, vec3(0, 1, 0)) * 0.3;
    vec3 col = water * bodyLight;

    vec3 R = reflect(-V, n);
    R.y = abs(R.y);
    float fres = 0.02 + 0.98 * pow(1.0 - max(dot(n, V), 0.0), 5.0);
    vec3 refl = skyWithClouds(R);
#ifdef RICH
    float mirror = g.jitter.z > 0.5 ? fres * 0.9 : 0.0;
    col = mix(col, mirror > 0.0 ? vec3(0.0) : refl, fres * 0.9);
#else
    col = mix(col, refl, fres * 0.9);
#endif
    // sun glitter
    vec3 H = normalize(g.sunDir.xyz + V);
    float sp = pow(max(dot(n, H), 0.0), 600.0) * 60.0 + pow(max(dot(n, H), 0.0), 80.0) * 0.6;
    col += g.sunColor.rgb * sp * g.sunDir.w * sunVis;
    // moon glitter
    vec3 Hm = normalize(g.moonDir.xyz + V);
    col += vec3(0.6, 0.7, 1.0) * pow(max(dot(n, Hm), 0.0), 400.0) * 8.0 * g.moonDir.w;
    // shoreline foam
    float foamN = noise2(p * 1.5 + vec2(t * 0.4, 0.0)) * 0.6 + noise2(p * 4.0 - vec2(0.0, t * 0.5)) * 0.4;
    float foam = (1.0 - smoothstep(0.0, 0.9, depth)) * smoothstep(0.35, 0.65, foamN + sin(depth * 6.0 - t * 2.0) * 0.2) * (1.0 - marsh);
    vec3 foamCol = (g.ambientSky.rgb * 1.5 + g.sunColor.rgb * daylight * 0.8);
    // whitecaps once the wind picks up
    float ws = g.wind.z;
    if (ws > 0.3) {
        float cap = noise2(p * 0.11 + vec2(t * 0.05, -t * 0.03)) * 0.6 + noise2(p * 0.6 - t * 0.2) * 0.4;
        float crest = clamp((1.0 - n.y) * 6.0, 0.0, 1.0);
        foam = max(foam, smoothstep(1.0 - (ws - 0.3) * 0.45, 1.0, cap) * (0.4 + 0.6 * crest) * (1.0 - smoothstep(200.0, 900.0, dist)));
    }
    col = mix(col, foamCol, clamp(foam, 0.0, 1.0) * 0.85);
    col = applyFog(col, vRel, -V);
    outColor = vec4(col, 1.0);
#ifdef RICH
    mirror *= (1.0 - clamp(foam, 0.0, 1.0) * 0.85) * fogKeep(vRel);
    outMotion = motionOf(g.reproj * vec4(vRel, 1.0)); outSurface = vec4(packDir(n), 0.04, KIND_WATER); outBase = vec4(0.0); outMirror = vec4(min(refl, vec3(60.0)) * mirror, mirror);
#endif
}
