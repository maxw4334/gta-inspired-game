#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;
void main() {
    vec4 a = g.invViewProj * vec4(vNdc, 0.5, 1.0);
    vec3 dir = normalize(a.xyz / a.w);
    vec3 col = skyColor(dir, true);
    vec3 sd = g.sunDir.xyz;
    float flash = g.wind.w;
    if (dir.y > 0.0) {
        // Where the view ray meets the cloud layer, look up cover/rain/storm in the weather map there:
        // storms on the horizon show up as dark towers in the right place, clear patches stay clear.
        float t = (CLOUD_H - g.camPos.y) / max(dir.y, 0.012);
        vec2 xz = g.camPos.xz + dir.xz * t;
        vec4 w = weatherAt(xz);
        float cn = cloudNoise(xz);
        float d = cloudDensityN(cn, w.r);
        // optical thickness: rain/storm cores are dark, broken up by the same noise so bases look lumpy
        float thick = clamp(w.r * 0.3 + (w.g * 0.8 + w.a * 0.5) * smoothstep(0.15, 0.75, cn), 0.0, 1.0);
        vec3 sunC = g.sunColor.rgb * step(0.0, sd.y);
        vec3 lit = sunC * 0.32 * (1.0 - thick * 0.85) * clamp(sd.y * 4.0, 0.0, 1.0)
                 + g.ambientSky.rgb * mix(1.25, 0.32, thick) + g.fogColor.rgb * 0.25 * (1.0 - thick);
        // bright rims toward the sun, warm at sunset
        float mu = max(dot(dir, sd), 0.0);
        lit += sunC * pow(mu, 5.0) * 0.7 * (1.0 - d * 0.6) * (1.0 - thick * 0.7);
        // lightning lights the cloud base, mostly around the strike
        if (flash > 0.001) {
            float ds = length(xz - (g.strike.xz + g.camPos.xz));
            lit += vec3(0.7, 0.75, 1.0) * flash * (0.3 + 3.0 * exp(-ds / 2500.0)) * (0.3 + w.a);
        }
        lit *= 0.7 + 0.6 * cn; // lumpy self-shadowing
        float far = exp(-t / 30000.0) * smoothstep(0.0, 0.05, dir.y);
        col = mix(col, lit, d * far * 0.95);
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
}
