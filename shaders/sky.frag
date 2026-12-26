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
        float d = cloudDensityN(cn, w.r), base = 1.0;
        if (g.weatherInfo2.y > 0.5 && dir.y > 0.02) {
            // up through the layer in a few steps: heaped tops, ragged edges, flat grey undersides
            const int N = 9; float pass_ = 1.0, bright = 0.0, th = 0.90 - w.r * 0.98, jit = hash12(gl_FragCoord.xy) * 0.5;
            vec2 sunStep = sd.xz / max(length(sd.xz), 0.05) * 160.0;
            // the finest lumps stay put through the layer, or every step would show as its own copy
            vec2 p0 = (xz + dir.xz / max(dir.y, 0.38) * 160.0 - g.cloudInfo.xy) / 1300.0;
            float crisp = clamp(dir.y * 5.0, 0.0, 1.0);
            float lumps = noise2(p0 * 10.9 + 1.3) * 0.08 + ((noise2(p0 * 23.0) - 0.5) * 0.09 + (noise2(p0 * 49.0) - 0.5) * 0.045 * crisp) * crisp;
            for (int i = 0; i < N; i++) {
                float h = (float(i) + jit) / float(N);
                vec2 q = xz + dir.xz / max(dir.y, 0.38) * h * 420.0, p = (q - g.cloudInfo.xy) / 1300.0;
                float big = noise2(p) * 0.5 + noise2(p * 2.13 + 3.1) * 0.27, fine = noise2(p * 4.7 + 7.7) * 0.15 + lumps;
                float den = smoothstep(th - 0.07, th + 0.15, big + fine - h * h * 0.16) * 0.50;
                if (den > 0.003) {
                    float toSun = noise2((q + sunStep - g.cloudInfo.xy) / 1300.0 * 2.13 + 3.1) - noise2(p * 2.13 + 3.1);
                    float lightHere = clamp(0.30 + 0.75 * h - toSun * 1.3 + fine * 0.9, 0.12, 1.35);
                    bright += pass_ * den * lightHere; pass_ *= 1.0 - den;
                }
            }
            d = 1.0 - pass_; base = d > 0.001 ? bright / d * 1.35 : 1.0;
        }
        // optical thickness: rain/storm cores are dark, broken up by the same noise so bases look lumpy
        float thick = clamp(w.r * 0.3 + (w.g * 0.8 + w.a * 0.5) * smoothstep(0.15, 0.75, cn), 0.0, 1.0);
        vec3 sunC = g.sunColor.rgb * step(0.0, sd.y);
        vec3 lit = sunC * 0.32 * (1.0 - thick * 0.85) * clamp(sd.y * 4.0, 0.0, 1.0)
                 + g.ambientSky.rgb * mix(1.25, 0.32, thick) + g.fogColor.rgb * 0.25 * (1.0 - thick);
        // bright rims toward the sun, warm at sunset
        float mu = max(dot(dir, sd), 0.0);
        lit += sunC * pow(mu, 5.0) * 0.7 * (1.0 - d * 0.6) * (1.0 - thick * 0.7);
        vec4 dusk = duskGlow(vec3(dir.x, dir.y * 0.45, dir.z)); lit += dusk.rgb * dusk.a * 0.6 * (1.0 - thick * 0.6); // sunset from below
        // lightning lights the cloud base, mostly around the strike
        if (flash > 0.001) {
            float ds = length(xz - (g.strike.xz + g.camPos.xz));
            lit += vec3(0.7, 0.75, 1.0) * flash * (0.3 + 3.0 * exp(-ds / 2500.0)) * (0.3 + w.a);
        }
        lit *= g.weatherInfo2.y > 0.5 ? mix(0.55, 1.15, clamp(base, 0.0, 1.2)) : 0.7 + 0.6 * cn; // lumpy self-shadowing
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
