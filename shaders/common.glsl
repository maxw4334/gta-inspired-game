// Shared uniform block and helpers. Positions are camera-relative (floating origin):
// world = rel + globals.camPos.xyz.
layout(set = 0, binding = 0, std140) uniform Globals {
    mat4 viewProj;
    mat4 invViewProj;
    mat4 shadowMat[2];
    vec4 camPos;        // xyz world camera position, w = time (s)
    vec4 sunDir;        // xyz toward sun, w = sun visible (0..1)
    vec4 sunColor;      // rgb sun radiance, w = night factor
    vec4 ambientSky;    // rgb, w = exposure
    vec4 ambientGround; // rgb, w = fog density
    vec4 fogColor;      // rgb horizon color, w = fog height falloff
    vec4 skyZenith;     // rgb, w = rain/cloud amount
    vec4 moonDir;       // xyz, w = moon intensity
    vec4 headlightPos;  // camera-relative, w = on
    vec4 headlightDir;  // xyz, w = cos(cutoff)
    vec4 params;        // x = shadow texel, y = cascade0 radius, z = shadow max dist, w = wetness
    vec4 worldInfo;     // x = heightmap origin, y = heightmap size (m), z = water level, w = city lights (0..1)
} g;

layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;
layout(set = 0, binding = 2) uniform sampler2D heightMap;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float noise2(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

// Sky radiance: CPU computes the scattering-based zenith/horizon/sun colours each frame,
// the shader shapes them per direction (cheap enough for phones).
vec3 skyColor(vec3 dir, bool withSun) {
    vec3 sd = g.sunDir.xyz;
    float y = dir.y;
    float horizonBlend = pow(1.0 - clamp(y, 0.0, 1.0), 4.0);
    vec3 col = mix(g.skyZenith.rgb, g.fogColor.rgb, horizonBlend);
    if (y < 0.0) col = mix(g.fogColor.rgb, g.ambientGround.rgb * 0.6, clamp(-y * 3.0, 0.0, 1.0));
    float mu = dot(dir, sd);
    // Mie forward glow around the sun, stronger near the horizon (sunsets).
    float glow = pow(max(mu, 0.0), 8.0) * 0.6 + pow(max(mu, 0.0), 64.0) * 1.2;
    float lowSun = 1.0 - clamp(sd.y * 2.5, 0.0, 1.0);
    col += g.sunColor.rgb * glow * (0.15 + 0.5 * lowSun) * clamp(1.0 - abs(y) * 0.8, 0.0, 1.0) * g.sunDir.w;
    if (withSun && g.sunDir.w > 0.0) {
        float disk = smoothstep(0.99955, 0.99975, mu);
        col += g.sunColor.rgb * disk * 40.0;
    }
    // Moon + stars at night.
    float night = g.sunColor.w;
    if (night > 0.0 && withSun) {
        float md = dot(dir, g.moonDir.xyz);
        col += vec3(0.8, 0.85, 1.0) * smoothstep(0.99935, 0.9996, md) * 3.0 * night;
        col += vec3(0.4, 0.5, 0.8) * pow(max(md, 0.0), 200.0) * 0.15 * night;
        if (y > 0.0) {
            vec3 sp = dir * 300.0;
            vec2 cell = floor(sp.xz / (sp.y + 60.0) * 200.0);
            float h = hash12(cell);
            float star = step(0.9965, h) * (0.5 + 0.5 * sin(g.camPos.w * 3.0 + h * 100.0));
            col += vec3(star) * night * clamp(y * 4.0, 0.0, 1.0) * (1.0 - g.skyZenith.w);
        }
    }
    return col;
}

vec3 applyFog(vec3 col, vec3 rel, vec3 viewDir) {
    float dist = length(rel);
    float worldY = rel.y + g.camPos.y;
    float density = g.ambientGround.w;
    float heightFactor = exp(-max(worldY, 0.0) * g.fogColor.w);
    float fogAmt = 1.0 - exp(-dist * density * heightFactor);
    vec3 fc = skyColor(normalize(vec3(viewDir.x, max(viewDir.y, 0.02), viewDir.z)), false);
    return mix(col, fc, clamp(fogAmt, 0.0, 1.0));
}

float sampleShadow(vec3 rel, vec3 n) {
    float dist = length(rel);
    if (dist > g.params.z) return 1.0;
    int c = dist < g.params.y ? 0 : 1;
    vec3 p = rel + n * (c == 0 ? 0.04 : 0.18);
    vec4 sp = g.shadowMat[c] * vec4(p, 1.0);
    vec3 uvz = sp.xyz / sp.w;
    if (uvz.x <= 0.0 || uvz.x >= 1.0 || uvz.y <= 0.0 || uvz.y >= 1.0 || uvz.z >= 1.0) return 1.0;
    // Atlas: cascade c occupies the c-th half horizontally.
    vec2 uv = vec2((uvz.x + float(c)) * 0.5, uvz.y);
    float t = g.params.x;
    float s = 0.0;
    s += texture(shadowMap, vec3(uv + vec2(-t, -t) * 0.75, uvz.z));
    s += texture(shadowMap, vec3(uv + vec2( t, -t) * 0.75, uvz.z));
    s += texture(shadowMap, vec3(uv + vec2(-t,  t) * 0.75, uvz.z));
    s += texture(shadowMap, vec3(uv + vec2( t,  t) * 0.75, uvz.z));
    s *= 0.25;
    float fade = smoothstep(g.params.z * 0.8, g.params.z, dist);
    return mix(s, 1.0, fade);
}

float terrainHeightAt(vec2 worldXZ) {
    vec2 uv = (worldXZ - g.worldInfo.xx) / g.worldInfo.y;
    // Outside the map it is open ocean: fade the clamped edge height to deep water.
    vec2 outside = max(-uv, uv - 1.0) * g.worldInfo.y;
    float o = clamp(max(outside.x, outside.y) / 300.0, 0.0, 1.0);
    return mix(texture(heightMap, uv).r, -40.0, o);
}
