#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// The clouds, marched through once for the whole sky, a strip a frame. They stand where cloudNoise() has them, so what is
// overhead is what throws the shadow; the lumps on them come out of a finer noise with height in it.
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

float noise3(vec3 p) { // two looks into the noise picture, one a floor above the other
    float z = floor(p.y), f = p.y - z; f = f * f * (3.0 - 2.0 * f);
    vec2 o = vec2(37.0, 17.0);
    return mix(noise2(p.xz + o * z), noise2(p.xz + o * (z + 1.0)), f);
}
float body(vec2 q) { return noise2(q / 1300.0) * 0.5 + noise2(q / 610.0 + 3.1) * 0.27 + noise2(q / 277.0 + 7.7) * 0.15 + 0.04; }
// p: xz among the clouds, y above their foot. n: the plan of the clouds there.
float solid(vec3 p, float n, float cover, float tall) {
    float h = p.y / tall; if (h <= 0.0 || h >= 1.0) return 0.0;
    float th = cloudEdge(cover) - 0.02; // as cloudDensityN: heaped up in the middle, thin at the rim
    return clamp((n - th - h * h * 0.24) * 7.0, 0.0, 1.0) * smoothstep(0.0, 0.07, h) * smoothstep(1.0, 0.75, h);
}

void main() {
    vec2 at = vec2(fract(vUV.x * 2.0), vUV.y) * 2.0 - 1.0; float r = length(at);
    if (r >= 1.0) { outColor = vec4(0.0); return; }
    float el = pow(1.0 - r, 1.0 / 0.7) * 1.5707963; vec3 dir = vec3(at / max(r, 1e-5) * cos(el), sin(el)).xzy;
    if (dir.y < 0.012) { outColor = vec4(0.0); return; }
    vec3 sd = g.sunDir.xyz, from = g.domeWork.xyz;
    const float DEEP = 900.0; int N = g.weatherInfo2.y > 0.5 ? 56 : 40;
    float t0 = max(CLOUD_H - from.y, 1.0) / dir.y, t1 = min((CLOUD_H + DEEP - from.y) / dir.y, t0 + 9000.0), dt = (t1 - t0) / float(N);
    float t = t0 + dt * hash12(gl_FragCoord.xy), left = 1.0, far = 0.0, seen = 0.0; vec3 col = vec3(0.0);
    vec3 sunC = g.sunColor.rgb * step(0.0, sd.y) * clamp(sd.y * 6.0, 0.0, 1.0), toSun = normalize(vec3(sd.x, max(sd.y, 0.12), sd.z));
    float mu = dot(dir, sd), rim = pow(max(mu, 0.0), 10.0) * 1.3 + pow(max(mu, 0.0), 90.0) * 2.5;
    vec4 dusk = duskGlow(vec3(dir.x, dir.y * 0.45, dir.z));
    for (int i = 0; i < N && left > 0.02; i++, t += dt) {
        vec3 p = vec3(from.x + dir.x * t, from.y + dir.y * t - CLOUD_H, from.z + dir.z * t);
        vec4 w = weatherAt(p.xz + g.cloudInfo.xy);
        float n = body(p.xz), tall = mix(420.0, 880.0, clamp(w.r * 0.7 + w.a * 0.5, 0.0, 1.0)), d = solid(p, n, w.r, tall);
        if (d <= 0.0) continue;
        float h = p.y / tall;
        // cauliflower: lumps eaten out of the rim, less out of the heart of it
        float lumps = noise3(p / 135.0) * 0.50 + noise3(p / 58.0 + 5.0) * 0.30 + noise3(p / 24.0 + 9.0) * 0.20;
        d = clamp((d - lumps * 0.68 * (1.0 - d * 0.62)) * 2.6, 0.0, 1.0);
        if (d <= 0.004) continue;
        float tau = 0.0, step_ = 45.0, off = 0.0; // how much cloud lies between here and the sun
        for (int k = 0; k < 4; k++) {
            off += step_; vec3 s = p + toSun * off; float sn = body(s.xz);
            tau += solid(s, sn, w.r, tall) * step_; step_ *= 1.7;
        }
        float thick = clamp(max(w.g * 0.8 + w.a * 0.5, max(g.cloudInfo.w * 0.9, g.cloudInfo.z * 0.6)), 0.0, 1.0);
        float sun = exp(-tau * 0.012) * 0.80 + exp(-tau * 0.0028) * 0.30; // straight through, and by way of the rest of the cloud
        vec3 sunHere = mix(sunC, dot(sunC, vec3(0.3, 0.5, 0.2)) * vec3(0.78, 0.92, 1.12), thick);
        vec3 lit = sunHere * sun * (0.34 + rim * exp(-tau * 0.006) * 0.35) * (1.0 - thick * 0.93)
                 + g.ambientSky.rgb * mix(0.62, 1.25, h) * mix(1.0, 0.45, thick) + g.fogColor.rgb * 0.22 * (1.0 - h) * (1.0 - thick);
        lit += dusk.rgb * dusk.a * 0.6 * (1.0 - thick * 0.6) * (1.2 - h); // sunset from below
        lit *= mix(1.0, 0.72 + 0.5 * lumps, 0.6);
        float a = 1.0 - exp(-d * dt * 0.022);
        col += lit * (a * left); far += t * a * left; seen += a * left; left *= 1.0 - a;
    }
    float keep = seen > 0.0 ? exp(-max(far / seen - 4000.0, 0.0) / 22000.0) * smoothstep(0.012, 0.06, dir.y) : 0.0;
    // the last of it is haze, not a hole in the sky
    float full = seen > 0.98 ? 1.0 / seen : 1.0;
    outColor = vec4(col, seen) * (keep * full);
}
