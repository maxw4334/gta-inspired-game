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
    vec4 wind;          // xy = ground wind (m/s, world xz), z = strength 0..1, w = lightning flash 0..1
    vec4 cloudInfo;     // xy = cloud drift offset (m), z = rain at camera, w = storm at camera
    vec4 strike;        // xyz = last lightning strike (camera-relative), w = sea state (wave scale)
    vec4 weatherInfo;   // x = weather map origin, y = weather map size (m), zw = world xz of the cloud shadow map's corner
    vec4 pointLight;    // xyz camera-relative position, w = radius (0 = off): explosions, muzzle flashes, fires
    vec4 pointColor;    // rgb radiance
    vec4 interiorMin;   // camera-relative box of the active walk-in interior, w = on
    vec4 interiorMax;
    vec4 spotPos;       // police helicopter searchlight: camera-relative position, w = intensity (0 = off)
    vec4 spotDir;       // xyz, w = cos(cutoff)
    vec4 weatherInfo2;  // x = heaviest rain anywhere on the map, y = 1: clouds with depth
    vec4 tunnel;        // undersea tunnel: camera-relative xz of its two mouths
    vec4 tunnelInfo;    // x half width (0: none), y how far the open cuts run inside the mouths (m), z = length
    vec4 localInfo;     // x = one texel of a local shadow (0: none), y = lamps with shadows, z = cars that give light, w bits: 1 the big shadow map is the moon's, 2 headlights, 4 searchlight
    mat4 localMat[12];  // nine lamps, the player's headlights, the searchlight, and from below (contact)
    vec4 lampPos[9];    // camera-relative, w = strength
    vec4 lampInfo[9];   // x = brightness, y = height squared: as in world/nightlight.cpp, z = softness in texels
    vec4 carPos[8];     // camera-relative middle of a car, w = headlights
    vec4 carDir[8];     // the way it points, as long as half the car; w = brake lamps
    vec4 glintPos[8];   // lamps mirrored in wet streets, camera-relative
    vec4 glintCol[8];
    vec4 shadeInfo;     // xy = corner of the shade grid, camera-relative, z = squares per metre, w = lamps in glintPos
    vec4 dome;          // from where the picture of the clouds was taken to where we are now, among the clouds; w = which half holds it
    vec4 domeWork;      // the one being drawn: xz among the clouds, y height it is seen from
    uvec4 shade[576];   // 48 x 48 squares: up to six lamps (+1, four bits each) whose shadows fall there; top bit: something stands there
#ifdef RICH
    mat4 reproj;        // from here (camera-relative now) to where it was in the last picture's clip space
    mat4 steady;        // viewProj without the jitter
    vec4 frame;         // xy = size of the picture being drawn (pixels), zw = one over that
    vec4 jitter;        // xy = this frame's offset (clip space), z = 1: reflections go to their own image, w = time of the last frame
    vec4 voxelAt;       // corner of the blocks round the camera (camera-relative), w = size of one; 0: no bounced light
    vec4 probeAt;       // the first light probe (camera-relative)
    vec4 probeShift;    // where a probe of this frame stood in the last one's grid; w: frame number
#endif
} g;
#ifdef RICH
#include "rich.glsl"
#endif

// Distance in from the nearer mouth of the undersea tunnel, or -1 off to the side of it.
float tunnelIn(vec3 rel) {
    if (g.tunnelInfo.x <= 0.0) return -1.0;
    vec2 d = (g.tunnel.zw - g.tunnel.xy) / g.tunnelInfo.z, r = rel.xz - g.tunnel.xy;
    if (abs(r.x * d.y - r.y * d.x) > g.tunnelInfo.x + 0.7) return -1.0;
    float s = dot(r, d);
    return min(s, g.tunnelInfo.z - s);
}

bool inInterior(vec3 rel) {
    return g.interiorMin.w > 0.5 && all(greaterThan(rel, g.interiorMin.xyz - 0.05)) && all(lessThan(rel, g.interiorMax.xyz + 0.05)) /* the walls lie right on the box */;
}

layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;
layout(set = 0, binding = 2) uniform sampler2D heightMap;
layout(set = 0, binding = 5) uniform sampler2D weatherMap; // r cloud cover, g rain, b ground wetness, a storm
layout(set = 0, binding = 7) uniform sampler2D noiseMap;   // 256x256 random values, repeating
layout(set = 0, binding = 11) uniform sampler2D nightMap; // rgb lamplight (square roots), a the height it lies at
layout(set = 0, binding = 12) uniform sampler2DShadow localMap; // shadows of single lights, 4 x 3 (renderer.cpp)
layout(set = 0, binding = 13) uniform sampler2D cloudDome;  // the clouds as seen from here, all round (dome.frag): two pictures side by side
layout(set = 0, binding = 8) uniform sampler2D cloudMap;   // how much sun gets through the clouds, drawn each frame (cloud.frag)

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float noise2(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    // the four corner values come out of a texture, blended by its filter: one lookup in place of four hashes
    return textureLod(noiseMap, fract(i / 256.0) + (u + 0.5) / 256.0, 0.0).r;
}

// Sky radiance: CPU computes the scattering-based zenith/horizon/sun colours each frame,
// the shader shapes them per direction (cheap enough for phones).
// The orange of a sunset or sunrise: low down and on the sun's side of the sky only, a little past its setting.
vec4 duskGlow(vec3 dir) { // colour, and how far it covers what is behind it
    float at = g.sunDir.y * 6.5, k = exp(-at * at) * (1.0 - g.skyZenith.w * 0.75);
    if (k < 0.01) return vec4(0.0);
    vec2 s = normalize(g.sunDir.xz);
    float side = clamp(dot(dir.xz, s) * 0.5 + 0.5, 0.0, 1.0), low = exp(-max(dir.y, 0.0) * 5.5);
    side *= side; float close_ = side * side;
    float rose = side * low * 0.45, gold = close_ * low * 0.85;
    vec3 c = mix(vec3(0.86, 0.36, 0.34), mix(vec3(0.98, 0.42, 0.17), vec3(1.15, 0.66, 0.26), exp(-max(dir.y, 0.0) * 16.0)), clamp(gold * 1.6, 0.0, 1.0));
    return vec4(c / max(g.ambientSky.w, 0.2), max(rose, gold) * k);
}

vec3 skyColor(vec3 dir, bool withSun) {
    vec3 sd = g.sunDir.xyz;
    float y = dir.y;
    float hz = 1.0 - clamp(y, 0.0, 1.0), hz4 = hz * hz * hz * hz, horizonBlend = mix(hz4 * hz4, hz4, 0.35);
    vec3 col = mix(g.skyZenith.rgb, g.fogColor.rgb, horizonBlend);
    if (y < 0.0) col = mix(g.fogColor.rgb, g.ambientGround.rgb * 0.6, clamp(-y * 3.0, 0.0, 1.0));
    vec4 dusk = duskGlow(dir);
    col = mix(col, dusk.rgb, dusk.a * smoothstep(-0.25, 0.0, y));
    if (g.sunDir.w > 0.0) {
    float mu = max(dot(dir, sd), 0.0), mu2 = mu * mu, mu8 = mu2 * mu2; mu8 *= mu8;
    // Mie forward glow around the sun, stronger near the horizon (sunsets).
    float mu64 = mu8 * mu8; mu64 *= mu64; mu64 *= mu64;
    float glow = (mu8 * 0.6 + mu64 * 1.2) * (1.0 - 0.85 * g.cloudInfo.w);
    float lowSun = 1.0 - clamp(sd.y * 2.5, 0.0, 1.0);
    col += g.sunColor.rgb * glow * (0.15 + 0.5 * lowSun) * clamp(1.0 - abs(y) * 0.8, 0.0, 1.0) * g.sunDir.w;
    if (withSun) {
        float disk = smoothstep(0.99940, 0.99962, mu);
        float a = length(dir - sd); // and the air alight around it
        col += g.sunColor.rgb * (disk * 40.0 + (2.4 * exp(-a * 34.0) + 0.42 * exp(-a * 7.0)) * g.sunDir.w * (1.0 - 0.85 * g.cloudInfo.w));
    }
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
            vec2 within = fract(sp.xz / (sp.y + 60.0) * 200.0) - 0.5;
            float h = hash12(cell), size = (h - 0.9982) / 0.0018; // one cell in 550
            float star = step(0.9982, h) * mix(0.10, 0.62, size * size * size) * smoothstep(0.50, 0.12, length(within)) * (0.88 + 0.12 * sin(g.camPos.w * 1.3 + h * 9000.0)); // most are faint, few bright, and they hardly twinkle
            col += mix(vec3(0.80, 0.88, 1.0), vec3(1.0, 0.92, 0.80), fract(h * 7919.0)) * star * night * clamp(y * 3.0, 0.0, 1.0) * (1.0 - g.skyZenith.w);
        }
    }
    return col;
}

vec4 weatherAt(vec2 worldXZ) {
    return texture(weatherMap, (worldXZ - g.weatherInfo.xx) / g.weatherInfo.y);
}

// Cloud layer shared by the sky (what you see) and the ground (cloud shadows), so they line up.
const float CLOUD_H = 1500.0;
float cloudNoise(vec2 worldXZ) {
    vec2 p = (worldXZ - g.cloudInfo.xy) / 1300.0;
    return noise2(p) * 0.5 + noise2(p * 2.13 + 3.1) * 0.27 + noise2(p * 4.7 + 7.7) * 0.15 + noise2(p * 10.9 + 1.3) * 0.08;
}
float cloudEdge(float cover) { return 0.665 - 0.58 * cover * mix(0.62, 1.0, cover); } // a fine day has a scatter of them, never an empty sky
float cloudDensityN(float n, float cover) {
    float th = cloudEdge(cover);
    return smoothstep(th - 0.02, th + 0.16, n);
}
float cloudDensity(vec2 worldXZ, float cover) { return cloudDensityN(cloudNoise(worldXZ), cover); }

// The whole sky on a disc: straight up in the middle, the horizon round the edge, where most of the room is.
vec2 domeAt(vec3 dir) {
    float r = 1.0 - pow(clamp(asin(clamp(dir.y, 0.0, 1.0)) * 0.63662, 0.0, 1.0), 0.7);
    return dir.xz / max(length(dir.xz), 1e-5) * r;
}
// Colour of the clouds that way (already dimmed by how much of them there is), and how much they hide.
vec4 cloudsAt(vec3 dir) {
    if (dir.y <= 0.004) return vec4(0.0);
    vec3 p = dir * ((CLOUD_H + 260.0 - g.camPos.y) / dir.y) + g.dome.xyz; // the picture is a moment old: look where that bit of cloud was then
    vec2 q = clamp(domeAt(normalize(p)) * 0.5 + 0.5, 0.002, 0.998);
    return textureLod(cloudDome, vec2((q.x + g.dome.w) * 0.5, q.y), 0.0);
}
vec3 skyWithClouds(vec3 dir) { vec3 c = skyColor(dir, false); vec4 k = cloudsAt(dir); return c * (1.0 - k.a) + k.rgb; }

// Cloud shadows: the same cloud field the sky draws, looked up along the sun ray. It is worked out once per frame into a
// small map around the camera (at ground height) and only read here.
const float CLOUD_MAP = 6144.0;
float cloudShade(vec3 world) {
    if (g.sunDir.y <= 0.02) return 1.0;
    vec2 q = world.xz - g.sunDir.xz / g.sunDir.y * world.y;
    return textureLod(cloudMap, (q - g.weatherInfo.zw) / CLOUD_MAP, 0.0).r;
}

// One of the small shadow maps. spread: how far apart the four looks are, in texels; lift: metres towards the light.
float localShadow(int k, vec3 rel, float spread) {
    vec4 sp = g.localMat[k] * vec4(rel, 1.0);
    if (sp.w <= 0.0) return 1.0;
    vec3 p = sp.xyz / sp.w; float t = g.localInfo.x * spread, e = g.localInfo.x;
    if (p.x <= 0.0 || p.x >= 1.0 || p.y <= 0.0 || p.y >= 1.0 || p.z >= 1.0) return 1.0;
    vec2 at = vec2(k & 3, k >> 2), lo = vec2(e), hi = vec2(1.0 - e); const vec2 grid = vec2(0.25, 1.0 / 3.0);
    return 0.25 * (texture(localMap, vec3((at + clamp(p.xy + vec2(-t, -0.4 * t), lo, hi)) * grid, p.z)) + texture(localMap, vec3((at + clamp(p.xy + vec2(0.4 * t, -t), lo, hi)) * grid, p.z))
                 + texture(localMap, vec3((at + clamp(p.xy + vec2(t, 0.4 * t), lo, hi)) * grid, p.z)) + texture(localMap, vec3((at + clamp(p.xy + vec2(-0.4 * t, t), lo, hi)) * grid, p.z)));
}

// How much of the light on the ground is kept from it by someone standing between it and a street lamp.
// The night map holds the sum of all lamps; each lamp's part in it is worked out again with the formula it was made with.
// The square of the grid this spot lies in: which lamps have a shadow there at all (renderer.cpp).
uint shadeAt(vec3 rel) {
    ivec2 c = ivec2(floor((rel.xz - g.shadeInfo.xy) * g.shadeInfo.z));
    if (any(lessThan(c, ivec2(0))) || any(greaterThan(c, ivec2(47)))) return 0u;
    int k = c.y * 48 + c.x; return g.shade[k >> 2][k & 3];
}
float lampShade(vec3 rel, vec3 n, float bright) {
    float raw = min(bright, 1.25); raw = max(raw / (1.0 - 0.75 * raw), 0.02);
    float left = 1.0;
    for (uint at = shadeAt(rel) & 0xffffffu; at != 0u; at >>= 4) {
        int i = int(at & 15u) - 1;
        vec3 d = rel - g.lampPos[i].xyz; float d2 = dot(d.xz, d.xz);
        if (d2 >= 400.0 || d.y > -0.5 || g.lampPos[i].w <= 0.0) continue;
        float q = d2 + g.lampInfo[i].y, share = min(g.lampInfo[i].x * 105.0 / ((q * q * 0.02 + q) * raw), 1.0);
        // plain to see or not there at all: a true share of the light would leave a smudge for every lamp in the street
        float weight = 0.80 * smoothstep(0.03, 0.24, share) * g.lampPos[i].w * (1.0 - smoothstep(220.0, 400.0, d2));
        if (weight > 0.012) left *= 1.0 - weight * (1.0 - localShadow(i, rel + n * 0.04, g.lampInfo[i].z)); // the look into the shadow map is the dear part
    }
    return left;
}

// The dark under feet and cars: is something just above this spot? One look close by, one wider and fainter.
float contactShade(vec3 rel, vec3 n) {
    if (g.localInfo.x <= 0.0 || n.y < 0.6 || (shadeAt(rel) & 0x80000000u) == 0u) return 1.0;
    // seen straight from below, so one position serves both looks and only the height differs
    vec3 p = (g.localMat[11] * vec4(rel + vec3(0.0, 0.32, 0.0), 1.0)).xyz; float up = 0.93 / 80.0, e = g.localInfo.x;
    if (p.x < 0.006 || p.x > 0.994 || p.y < 0.006 || p.y > 0.994) return 1.0;
    const vec2 grid = vec2(0.25, 1.0 / 3.0); vec2 at = (vec2(3.0, 2.0) + p.xy) * grid;
    vec2 q = vec2(0.0008, 0.0008) * grid, w = vec2(0.0040, 0.0016) * grid, v = vec2(-0.0016, 0.0040) * grid;
    float a = texture(localMap, vec3(at + q, p.z)) + texture(localMap, vec3(at - q, p.z));
    float b = texture(localMap, vec3(at + w, p.z + up)) + texture(localMap, vec3(at - w, p.z + up)) + texture(localMap, vec3(at + v, p.z + up)) + texture(localMap, vec3(at - v, p.z + up));
    return (0.30 + 0.35 * a) * (0.22 + 0.195 * b);
}

// Light from lamps, neon and shop windows, worked out when the map was built (world/nightlight.cpp).
// kept: how much of it people and posts let through (1: all).
vec3 nightLight(vec3 world, vec3 n, bool shaded, out float kept) {
    kept = 1.0;
    vec4 t = textureLod(nightMap, (world.xz - g.worldInfo.x) / g.worldInfo.y, 0.0);
    float h = world.y - (t.a * 127.5 - 12.0); // above the ground or deck it lies on
    float k = smoothstep(-2.5, -0.8, h) / (1.0 + max(h - 1.0, 0.0) * max(h - 1.0, 0.0) * 0.035);
    vec3 c = t.rgb * t.rgb * 3.0;
    float bright = max(c.r, max(c.g, c.b));
    if (shaded && k * bright > 0.001 && k > 0.01 && g.localInfo.y > 0.0)
        kept = lampShade(world - g.camPos.xyz, n, bright);
    return c * k * kept * (0.62 + 0.38 * n.y);
}

// Lightning: brightens everything a little, more toward the strike.
vec3 pointLightAt(vec3 rel, vec3 n) {
    if (g.pointLight.w <= 0.0) return vec3(0.0);
    vec3 d = g.pointLight.xyz - rel;
    float dist = length(d);
    float att = clamp(1.0 - dist / g.pointLight.w, 0.0, 1.0);
    return g.pointColor.rgb * att * att * (max(dot(n, d / max(dist, 0.01)), 0.0) * 0.8 + 0.2);
}

vec3 lightningLight(vec3 rel) {
    if (g.wind.w <= 0.001) return vec3(0.0);
    float d = length(rel - g.strike.xyz);
    return vec3(0.75, 0.8, 1.0) * g.wind.w * (0.3 + 3.0 * exp(-d / 900.0));
}

vec3 applyFog(vec3 col, vec3 rel, vec3 viewDir) {
    float dist = length(rel);
    float worldY = rel.y + g.camPos.y;
    float density = g.ambientGround.w;
    float heightFactor = exp(-max(worldY, 0.0) * g.fogColor.w);
    float fogAmt = 1.0 - exp(-dist * density * heightFactor);
    fogAmt = min(fogAmt - (g.weatherInfo2.y > 0.5 ? 0.004 : 0.010), 1.0); // none to be seen close by
    if (fogAmt > 0.0) col = mix(col, skyColor(normalize(vec3(viewDir.x, max(viewDir.y, 0.02), viewDir.z)), false), fogAmt);
    // Rain curtains: grey out distance through wherever it is raining along the view (sampled at two points),
    // so a downpour over the keys reads as a grey wall from a dry city.
    if (g.weatherInfo2.x <= 0.0) return col;
    vec2 c2 = g.camPos.xz;
    float r1 = weatherAt(c2 + rel.xz * 0.5).g, r2 = weatherAt(c2 + rel.xz).g;
    float rainPath = max(r1, r2) * 0.6 + min(r1, r2) * 0.4;
    float veil = 1.0 - exp(-dist * rainPath * 0.0016);
    vec3 rainCol = g.ambientSky.rgb * 0.75 + g.fogColor.rgb * 0.25;
    return mix(col, rainCol, clamp(veil, 0.0, 0.92));
}

// How much of what lies there is left after the haze in between.
float fogKeep(vec3 rel) {
    return clamp(exp(-length(rel) * g.ambientGround.w * exp(-max(rel.y + g.camPos.y, 0.0) * g.fogColor.w)), 0.0, 1.0);
}

// One look into the near (0) or far (1) half of the big shadow map. plain: two taps in place of four.
float shadowLook(int c, vec3 rel, vec3 n, bool plain) {
    vec3 uvz = (g.shadowMat[c] * vec4(rel + n * (c == 0 ? 0.04 : 0.18), 1.0)).xyz;
    if (uvz.x <= 0.0 || uvz.x >= 1.0 || uvz.y <= 0.0 || uvz.y >= 1.0 || uvz.z >= 1.0) return 1.0;
    // Atlas: cascade c occupies the c-th half horizontally.
    vec2 uv = vec2((uvz.x + float(c)) * 0.5, uvz.y);
    float t = g.params.x;
    if (plain) return 0.5 * (texture(shadowMap, vec3(uv + vec2(-t, -0.4 * t) * 0.75, uvz.z)) + texture(shadowMap, vec3(uv + vec2(t, 0.4 * t) * 0.75, uvz.z)));
    float s = texture(shadowMap, vec3(uv + vec2(-t, -t) * 0.75, uvz.z));
    s += texture(shadowMap, vec3(uv + vec2( t, -t) * 0.75, uvz.z));
    s += texture(shadowMap, vec3(uv + vec2(-t,  t) * 0.75, uvz.z));
    s += texture(shadowMap, vec3(uv + vec2( t,  t) * 0.75, uvz.z));
    return s * 0.25;
}

// The sharp shadows melt into the coarse ones over the last stretch: a hard line between them would sweep over the street as the camera moves.
float sampleShadow(vec3 rel, vec3 n, bool plain) {
    float dist = length(rel);
    if (dist > g.params.z) return 1.0;
    float far_ = smoothstep(g.params.y * 0.7, g.params.y, dist), s = 0.0;
    if (far_ < 1.0) s += (1.0 - far_) * shadowLook(0, rel, n, plain);
    if (far_ > 0.0) s += far_ * shadowLook(1, rel, n, plain || g.weatherInfo2.y < 0.5); // phones: far off, two taps will do
    return mix(s, 1.0, smoothstep(g.params.z * 0.8, g.params.z, dist));
}

float sampleShadow(vec3 rel, vec3 n) { return sampleShadow(rel, n, false); }

float terrainHeightAt(vec2 worldXZ) {
    vec2 uv = (worldXZ - g.worldInfo.xx) / g.worldInfo.y;
    // Outside the map it is open ocean: fade the clamped edge height to deep water.
    vec2 outside = max(-uv, uv - 1.0) * g.worldInfo.y;
    float o = clamp(max(outside.x, outside.y) / 300.0, 0.0, 1.0);
    return mix(texture(heightMap, uv).r, -40.0, o);
}
