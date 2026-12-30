#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;
#ifdef RICH
layout(location = 1) out vec2 outMotion;
layout(location = 2) out vec4 outSurface;
layout(location = 4) out vec4 outBase;    // root of the colour that bounced light falls on, a = 1: there is any
layout(location = 3) out vec4 outMirror;
#endif
void main() {
    vec4 a = g.invViewProj * vec4(vNdc, 0.5, 1.0);
    vec3 dir = normalize(a.xyz / a.w);
    vec3 col = skyColor(dir, true);
    float flash = g.wind.w;
    if (dir.y > 0.0) {
        vec4 k = cloudsAt(dir);
        if (flash > 0.001) { // lightning lights the cloud base, mostly around the strike
            vec2 xz = g.camPos.xz + dir.xz * ((CLOUD_H - g.camPos.y) / max(dir.y, 0.012)); float ds = length(xz - (g.strike.xz + g.camPos.xz));
            k.rgb += vec3(0.7, 0.75, 1.0) * flash * (0.3 + 3.0 * exp(-ds / 2500.0)) * (0.3 + weatherAt(xz).a) * k.a;
        }
        col = col * (1.0 - k.a) + k.rgb;
    }
    // Rain shafts hanging under storm cells near the horizon.
    if (dir.y < 0.25) {
        float veil = 0.0;
        for (int i = 1; i <= 6; i++) {
            float dist = float(i) * 1200.0;
            float h = g.camPos.y + dir.y * dist;
            veil += weatherAt(g.camPos.xz + dir.xz * dist).g * smoothstep(CLOUD_H * 0.9, CLOUD_H * 0.4, h);
        }
        veil = 1.0 - exp(-veil * 0.5);
        vec3 shaft = g.ambientSky.rgb * 0.6 + g.fogColor.rgb * 0.2 + vec3(0.6, 0.65, 0.8) * flash * 0.6;
        col = mix(col, shaft, veil * 0.85);
    }
    outColor = vec4(col, 1.0);
#ifdef RICH
    outMotion = motionOf(g.reproj * vec4(dir, 0.0)); outSurface = vec4(0.5, 0.5, 1.0, KIND_NONE); outMirror = vec4(0.0); outBase = vec4(0.0);
#endif
}
