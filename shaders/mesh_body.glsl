// Surface shading shared by mesh.frag (the world) and skin.frag (people, CHARACTER defined).
layout(location = 0) in vec3 vRel;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vColor;
layout(location = 3) in vec2 vUV;
layout(location = 4) flat in uvec4 vParams;
layout(location = 5) in vec3 vLocal;
layout(location = 6) flat in vec4 vInst;
#ifdef CHARACTER
layout(location = 7) flat in vec4 vSecond; // second colour of the part (hair for faces, shirt trim for tops), w = beard
layout(location = 8) flat in vec3 vEyes;
layout(location = 9) flat in vec4 vLook;   // top style, bottom style, hairline painted, eyes left/right
#endif
layout(location = 0) out vec4 outColor;

const uint MAT_DEFAULT = 0u, MAT_FACADE = 1u, MAT_ROAD = 2u, MAT_TERRAIN = 3u, MAT_GLASS = 4u,
           MAT_EMISSIVE = 5u, MAT_PAINT = 6u, MAT_FOLIAGE = 7u, MAT_SIDEWALK = 8u, MAT_NEON = 9u, MAT_ROOF = 10u;

#ifdef CHARACTER
#include "character.glsl"
#endif

void main() {
    // Dither out geometry that ends up right in front of the camera (palm trunks, lamp posts, walls the
    // camera is squeezed against) instead of showing its inside.
    float camDist = length(vRel);
    bool ownCar = (uint(max(vInst.w, 0.0) + 0.5) & 8u) != 0u;
#ifndef SOLID // the solid version is used for everything that can't be this close: without discard the GPU can skip hidden pixels
    if (camDist < 1.1 && !ownCar) {
        float pattern = fract(dot(floor(gl_FragCoord.xy), vec2(0.5, 0.25)) + fract(gl_FragCoord.y * 0.5) * 0.5);
        if (pattern > (camDist - 0.35) / 0.75) discard;
    }
#endif
    vec3 n = normalize(vNormal);
    if (!gl_FrontFacing) n = -n;
    vec3 world = vRel + g.camPos.xyz;
    // derivatives up front (uniform control flow): road uv → world frame for wet reflections
    vec3 dpx = dFdx(world), dpy = dFdy(world);
    mat2 duv = mat2(dFdx(vUV), dFdy(vUV));
    vec3 V = normalize(-vRel);
    vec3 albedo = vColor.rgb;
    float ao = vColor.a;
    float spec = 0.0, gloss = 16.0;
    vec3 emissive = vec3(0.0);
    uint mat = vParams.x;
    float worn = 0.0; // paint that has lost its shine
    float night = g.worldInfo.w; // city lights factor
    vec4 wx = weatherAt(world.xz);
    float up = smoothstep(0.35, 0.9, n.y);
    float tube = world.y < 0.5 ? tunnelIn(vRel) : -1.0; // the road under the bay
    bool indoor = vParams.z == 9u || tube > g.tunnelInfo.y || inInterior(vRel); // walk-in interiors (worldgen style 9 / active box): ceiling lamps, dry
    bool cabin = mat == MAT_DEFAULT && vParams.z == 78u; // inside a car (car_cabin.inl)
    float wet = indoor || cabin ? 0.0 : wx.b * mix(0.45, 1.0, up); // walls catch less than the ground
    float rainHere = wx.g;

#ifdef CHARACTER
    vec3 sss = vec3(0.0);   // light bleeding past the terminator (skin)
    float sheen = 0.0;
    shadeCharacter(mat, camDist, albedo, n, spec, gloss, ao, sss, sheen);
#else
    if (mat == MAT_FACADE) {
        // Procedural windows: uv = (metres along wall, metres up).
        uint style = vParams.z;
        float floorH = style == 2u ? 4.2 : 3.4;
        float winW = style == 1u ? 1.6 : (style == 3u ? 3.0 : 2.2);
        vec2 cell = vec2(vUV.x / winW, vUV.y / floorH);
        vec2 f = fract(cell);
        vec2 id = floor(cell);
        float frameX = style == 3u ? 0.04 : 0.16;
        float isWin = step(frameX, f.x) * step(f.x, 1.0 - frameX) * step(0.25, f.y) * step(f.y, 0.88);
        if (vUV.y < 3.6 && style != 3u) isWin *= 0.0; // ground floor handled by storefront band
        if (abs(n.y) > 0.5) isWin = 0.0;
        float seed = float(vParams.w);
        float r = hash12(id + seed * 7.13);
        vec3 glass = mix(vec3(0.05, 0.08, 0.12), vec3(0.25, 0.35, 0.45), r * 0.5);
        albedo = mix(albedo, glass, isWin);
        spec = mix(0.04, 0.6, isWin); gloss = mix(8.0, 96.0, isWin);
        float lit = step(0.62, hash12(id * 1.7 + seed)) * night;
        vec3 warm = mix(vec3(1.0, 0.75, 0.45), vec3(0.75, 0.85, 1.0), hash12(id + 3.1));
        // fake interior: brighter ceiling light near the top of the pane, blinds on some windows
        float blind = hash12(id + 17.0) > 0.7 ? 0.35 + 0.65 * step(0.5, fract(f.y * 14.0)) : 1.0;
        float interior = mix(0.55, 1.0, smoothstep(0.25, 0.88, f.y)) * blind;
        // rooms behind the glass: where the view through the pane lands on a back wall, side wall, floor or ceiling
        vec3 tan_ = normalize(vec3(n.z, 0.0, -n.x) + vec3(1e-5, 0.0, 0.0));
        float along = duv[0].x * dot(dpx, tan_) + duv[1].x * dot(dpy, tan_);
        vec3 into = vec3(dot(-V, tan_) * (along < 0.0 ? -1.0 : 1.0), -V.y, max(dot(-V, -n), 0.05));
        float farOff = smoothstep(35.0, 90.0, length(vRel));
        if (lit * isWin > 0.0) {
            vec3 q = vec3((f.x - 0.5) * winW, f.y * floorH, 0.0);
            vec3 half_ = vec3(winW * 0.95, 0.0, 3.2);
            float tx = (sign(into.x) * half_.x - q.x) / (abs(into.x) < 1e-3 ? 1e-3 : into.x), tz = half_.z / into.z;
            float ty = ((into.y > 0.0 ? floorH * 0.94 : 0.1) - q.y) / (abs(into.y) < 1e-3 ? 1e-3 : into.y);
            float tt = min(min(abs(tx), abs(ty)), tz);
            vec3 at = q + into * tt;
            float shade = tt == tz ? 0.75 : tt == abs(tx) ? 0.55 : into.y > 0.0 ? 1.15 : 0.35;
            float furn = step(at.y, 0.7 + 0.9 * hash12(floor(vec2(at.x * 1.1 + id.x * 3.0, id.y)))) * float(tt == tz); // cupboards, sofas
            shade *= mix(1.0, 0.35, furn) * mix(1.15, 0.6, clamp(at.z / 3.2, 0.0, 1.0));
            interior = mix(shade, 0.62, farOff) * blind;
        }
        emissive += warm * isWin * lit * interior * (0.20 + 0.34 * hash12(id + 9.0));
        // Storefront band on ground floor: big glass, lit at night.
        if (vUV.y < 3.6 && style != 3u && abs(n.y) < 0.5) {
            float sf = step(0.6, vUV.y) * step(vUV.y, 3.0) * step(0.08, fract(vUV.x / 6.0)) * step(fract(vUV.x / 6.0), 0.92);
            albedo = mix(albedo * 0.8, vec3(0.06, 0.08, 0.1), sf);
            spec = mix(spec, 0.5, sf);
            float shop = floor(vUV.x / 6.0), kind = hash12(vec2(shop, seed) * 1.31 + 5.0), open = step(0.3, hash12(floor(vec2(vUV.x / 6.0, seed))));
            if (sf * night * open > 0.0) { // a shop floor: shelves of goods along the back and sides, strip lights
                vec3 q = vec3((fract(vUV.x / 6.0) - 0.5) * 6.0, vUV.y, 0.0);
                float tx = (sign(into.x) * 2.9 - q.x) / (abs(into.x) < 1e-3 ? 1e-3 : into.x), tz = 4.5 / into.z;
                float ty = ((into.y > 0.0 ? 3.2 : 0.05) - q.y) / (abs(into.y) < 1e-3 ? 1e-3 : into.y);
                float tt = min(min(abs(tx), abs(ty)), tz);
                vec3 at = q + into * tt, c;
                vec3 wall = mix(vec3(0.78, 0.70, 0.58), vec3(0.62, 0.72, 0.76), kind);
                if (tt == abs(ty)) {
                    float lamp = smoothstep(0.30, 0.20, abs(fract(at.x / 2.0) - 0.5) * 2.0) * step(0.15, fract(at.z / 1.5));
                    c = into.y > 0.0 ? vec3(0.45) + lamp * vec3(1.5, 1.45, 1.3) : wall * mix(0.40, 0.30, step(0.5, fract((floor(at.x / 0.6) + floor(at.z / 0.6)) * 0.5)));
                } else {
                    float across = tt == tz ? at.x : at.z;
                    float row = at.y / 0.52, unit = floor(across / 0.17);
                    vec2 cellId = vec2(unit, floor(row)) + shop * 7.0;
                    float h = hash12(cellId), goods = step(at.y, 2.1) * step(0.10, fract(row)) * step(fract(row), 0.45 + 0.45 * h) * step(0.08, fract(across / 0.17));
                    vec3 col = 0.25 + 0.75 * vec3(hash12(cellId + 1.7), hash12(cellId + 4.1), hash12(cellId + 9.3));
                    c = mix(wall * (at.y < 2.1 ? 0.35 : 0.85), col * 0.75, goods) * (tt == tz ? 0.9 : 0.75);
                }
                c *= mix(1.1, 0.65, clamp(at.z / 4.5, 0.0, 1.0));
                emissive += mix(c, wall * 0.55, farOff) * vec3(1.0, 0.90, 0.74) * 0.42 * sf * night;
            }
        }
    } else if (mat == MAT_ROAD) {
        // uv.x = metres across (centre 0), uv.y = metres along. style: 0 street, 1 avenue, 2 highway, 3 plain/intersection
        float grain = noise2(world.xz * 3.0) * 0.08 + noise2(world.xz * 0.15) * 0.08;
        albedo = vec3(0.16 + grain) * vec3(1.0, 1.0, 1.03);
        uint style = vParams.z;
        float halfW = float(vParams.w) * 0.5;
        float ax = abs(vUV.x);
        float line = 0.0; vec3 lineCol = vec3(0.9);
        if (style != 3u) {
            if (style == 0u) { line = step(ax, 0.1) * step(fract(vUV.y / 6.0), 0.5); lineCol = vec3(0.95, 0.95, 0.9); }
            else { line = step(abs(ax - 0.2), 0.08); lineCol = vec3(0.95, 0.75, 0.15); }
            float edge = step(abs(ax - (halfW - 0.6)), 0.08);
            line = max(line, edge);
            if (style >= 1u) {
                float lane = step(abs(ax - halfW * 0.5), 0.07) * step(fract(vUV.y / 9.0), 0.4);
                line = max(line, lane);
            }
        }
        albedo = mix(albedo, lineCol, line * 0.9);
        spec = 0.05 + wet * 0.5; gloss = 24.0 + wet * 100.0;
    } else if (mat == MAT_TERRAIN) {
        float nn = noise2(world.xz * 0.35) * 0.5 + noise2(world.xz * 2.1) * 0.25 + noise2(world.xz * 0.04) * 0.5;
        albedo *= 0.8 + 0.35 * nn;
    } else if (mat == MAT_SIDEWALK) {
        vec2 tile = fract(world.xz / 1.5);
        float seam = step(0.96, max(tile.x, tile.y));
        albedo *= (0.92 + 0.1 * noise2(world.xz * 1.3)) * (1.0 - seam * 0.25);
        spec = 0.04 + wet * 0.3;
    } else if (mat == MAT_GLASS) {
        spec = 0.8; gloss = 128.0;
    } else if (mat == MAT_PAINT) {
        spec = 0.5; gloss = 64.0;
        // metal flakes in the base coat: a fine sparkle up close, and the colour deepens toward the edges
        float face = max(dot(n, V), 0.0);
        if (camDist < 9.0) albedo *= 1.0 + (hash12(floor(vLocal.xz * 900.0) + floor(vLocal.y * 900.0)) - 0.5) * 0.10 * (1.0 - camDist / 9.0);
        albedo *= mix(0.72, 1.06, face);
        if (vParams.z == 77u && (vUV.x > 0.01 || vUV.y > 0.01)) { // crashed: scraped to primer and metal, crumpled paint gone dull
            vec2 q = abs(vNormal.x) > 0.6 ? vLocal.zy : abs(vNormal.y) > 0.6 ? vLocal.xz : vLocal.xy;
            float fine = noise2(vec2(q.x * 7.0, q.y * 130.0)), streak = fine * 0.6 + noise2(vec2(q.x * 3.0, q.y * 22.0)) * 0.4;
            float primer = smoothstep(0.0, 0.16, vUV.x * 1.05 - streak), metal = smoothstep(0.0, 0.14, vUV.x * 0.85 - streak);
            float crackle = (1.0 - smoothstep(0.0, 0.05, abs(noise2(q * 19.0 + 5.0) - 0.5))) * smoothstep(0.35, 0.9, vUV.y) * smoothstep(0.45, 0.7, noise2(q * 5.0));
            albedo = mix(albedo, mix(albedo * 0.45, vec3(0.16), 0.55), max(primer * 0.9, crackle * 0.55));
            albedo = mix(albedo, vec3(0.34, 0.35, 0.37) * (0.7 + 0.6 * fine), metal);
            albedo *= 1.0 - 0.45 * vUV.y * noise2(q * 6.0);
            worn = clamp(max(primer * 0.85, vUV.y * 0.45), 0.0, 0.9);
        }
    } else if (cabin) {
        // vParams.w: 0 plastic, 1 cloth, 2 leather, 3 carpet, 4 wood, 5 metal, 6 screen glass, 7 carbon fibre
        uint kind = vParams.w;
        vec2 q = vec2(vLocal.x + vLocal.z * 0.37, vLocal.y + vLocal.z * 0.71);
        float near = 1.0 - smoothstep(1.2, 3.5, camDist);
        if (kind == 0u) { albedo *= 1.0 + (noise2(q * 520.0) - 0.5) * 0.22 * near; spec = 0.10; gloss = 22.0; }
        else if (kind == 1u) { vec2 w = q * 700.0; albedo *= 1.0 + (sin(w.x) * sin(w.y) * 0.10 * (1.0 - smoothstep(0.45, 1.1, camDist)) + (noise2(q * 160.0) - 0.5) * 0.24) * near; }
        else if (kind == 2u) { float cr = noise2(q * 240.0) * 0.6 + noise2(q * 95.0) * 0.4; albedo *= 0.90 + 0.22 * cr * near + 0.10 * (1.0 - near); spec = 0.20; gloss = 34.0; }
        else if (kind == 3u) albedo *= 0.75 + 0.5 * mix(0.5, noise2(vLocal.xz * 330.0), near);
        else if (kind == 4u) { float gr = noise2(vec2(vLocal.x * 7.0 + vLocal.z * 5.0, (vLocal.y + vLocal.z * 0.3) * 120.0)); albedo *= 0.62 + 0.75 * gr; spec = 0.45; gloss = 90.0; }
        else if (kind == 5u) { spec = 0.60; gloss = 60.0; albedo *= 0.94 + 0.12 * noise2(vec2(vLocal.x * 20.0, vLocal.y * 700.0)) * near; }
        else if (kind == 6u) { spec = 0.55; gloss = 160.0; }
        else { vec2 w = floor(q * 210.0); float tw = mod(w.x + w.y, 2.0); albedo *= mix(1.0, 0.55 + 0.9 * tw, near); spec = 0.5; gloss = 120.0; }
    } else if (mat == MAT_EMISSIVE) {
        // vParams.y: 1 = always on, 2 = only at night, 3 = brake/tail (instance driven)
        float on = vParams.y == 2u ? night : 1.0;
        emissive += albedo * on * 2.5 * (vParams.y == 3u ? vInst.x * 2.2 : 1.0);
        if (vParams.y == 4u) emissive = albedo * vInst.z * 6.0; // headlights
        if (vParams.y >= 5u) { // reversing lamp, then indicators (vInst.w: 1 reverse, 2 left, 4 right)
            uint bits = uint(vInst.w + 0.5);
            uint need = vParams.y == 5u ? 1u : (vLocal.x > 0.0 ? 2u : 4u);
            emissive = albedo * ((bits & need) != 0u ? 4.0 : 0.0);
        }
        if (vParams.y >= 3u) { spec = 0.5; gloss = 90.0; }
    } else if (mat == MAT_NEON) {
        float flick = 0.85 + 0.15 * sin(g.camPos.w * 2.0 + float(vParams.w));
        emissive += albedo * (0.4 + night * 2.2) * flick;
    } else if (mat == MAT_FOLIAGE) {
        albedo *= 0.85 + 0.3 * noise2(vLocal.xz * 4.0);
    } else if (mat == MAT_ROOF) {
        albedo *= 0.85 + 0.15 * noise2(world.xz * 0.8);
    }
#endif
    emissive += albedo * vInst.x * (mat == MAT_EMISSIVE ? 0.0 : 1.0);

    // Wet surfaces: darker, glossier; puddles on roads and pavements reflect the sky and the lights.
    if (wet > 0.01 && mat != MAT_GLASS && mat != MAT_EMISSIVE && mat != MAT_NEON) {
        albedo *= mix(1.0, mat == MAT_PAINT || mat == 11u ? 0.85 : 0.6, wet);
        spec = max(spec, wet * up * 0.35);
        gloss = mix(gloss, 110.0, wet * up);
        if (mat == MAT_ROAD || mat == MAT_SIDEWALK || mat == MAT_ROOF) {
            float pn = noise2(world.xz * 0.21) * 0.65 + noise2(world.xz * 0.93 + 7.0) * 0.35;
            float pud = smoothstep(0.6, 0.68, pn + (wet - 1.0) * 0.35) * up * smoothstep(0.3, 0.8, wet);
            albedo *= 1.0 - pud * 0.6;
            spec = mix(spec, 0.9, pud);
            gloss = mix(gloss, 600.0, pud);
            // rain ripples
            float t = g.camPos.w;
            vec2 rp = vec2(noise2(world.xz * 6.0 + t * 3.0), noise2(world.xz * 6.0 - t * 2.7 + 11.0)) - 0.5;
            n = normalize(n + vec3(rp.x, 0.0, rp.y) * (0.06 + 0.25 * rainHere) * pud * (1.0 - smoothstep(8.0, 35.0, camDist)));
        }
    }

    // Lighting
    vec3 L = g.sunDir.xyz;
    float ndl = max(dot(n, L), 0.0);
    float sh = ndl > 0.0 ? sampleShadow(vRel, n) : 0.0;
    if (ndl > 0.0) sh *= cloudShade(world);
    vec3 sunLight = g.sunColor.rgb * ndl * sh * g.sunDir.w;
#ifdef CHARACTER
    {
        float raw = dot(n, L);
        vec3 wrap = clamp((vec3(raw) + sss) / (1.0 + sss), 0.0, 1.0);
        sunLight = g.sunColor.rgb * mix(vec3(ndl), wrap * wrap, step(0.001, sss.r)) * (raw > 0.0 ? sh : mix(1.0, sh, 0.5) * sampleShadow(vRel, vec3(0.0))) * g.sunDir.w;
        float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0);
        sunLight += g.sunColor.rgb * sheen * rim * sh * ndl * g.sunDir.w;
    }
#endif
    vec3 H = normalize(L + V);
    vec3 specular = g.sunColor.rgb * spec * pow(max(dot(n, H), 0.0), gloss) * sh * g.sunDir.w * ndl * (gloss + 8.0) / 8.0 * 0.15;
    // Moon light
    vec3 moonL = g.moonDir.xyz;
    vec3 moonLight = vec3(0.22, 0.3, 0.5) * g.moonDir.w * max(dot(n, moonL), 0.0);
    // Hemisphere ambient
    vec3 amb = mix(g.ambientGround.rgb, g.ambientSky.rgb, n.y * 0.5 + 0.5) * ao;
    amb += lightningLight(vRel) * (n.y * 0.4 + 0.6) * ao;
    // ceiling lamps: constant after tone mapping (divide out the sky-driven auto exposure) so a shop looks the same day or night
    if (indoor) amb = amb * 0.15 + vec3(1.0, 0.94, 0.84) * (0.78 + 0.18 * max(-n.y, 0.0) + 0.12 * n.y) * ao * 0.4 / max(g.ambientSky.w, 0.2);
    if (tube > g.tunnelInfo.y) amb *= 0.86 + 0.14 * cos((tube - g.tunnelInfo.y) * 0.6283 - 2.5); // pools of light under the lamps, every 10 m
    if (cabin) amb = mix(amb, (g.ambientSky.rgb * 0.6 + g.ambientGround.rgb * 0.4) * ao, 0.45) * 1.7 + g.sunColor.rgb * g.sunDir.w * max(L.y, 0.0) * 0.05 * ao + vec3(0.010, 0.012, 0.016) * night; // daylight bounces around in there; the dials' glow at night
    // Sky reflection for glossy surfaces
    vec3 R = reflect(-V, n);
    float fres = pow(1.0 - max(dot(n, V), 0.0), 5.0);
#ifdef CHARACTER
    vec3 refl = skyColor(R, false) * spec * (fres * 0.35 + 0.02) * ao; // skin and cloth aren't mirrors
#else
    vec3 refl = skyColor(R, false) * (spec * 0.6 + fres * spec) ;
    bool burnt = (uint(max(vInst.w, 0.0) + 0.5) & 16u) != 0u;
    if (mat == MAT_PAINT && burnt) { refl *= 0.15; specular *= 0.1; }
    else if (mat == MAT_PAINT) {
        // clear coat: a sharp, thin mirror over the colour. Below the horizon it shows the street, not the sky.
        float coat = 0.045 + 0.75 * fres;
        vec3 ground = (g.ambientGround.rgb * 0.8 + g.sunColor.rgb * g.sunDir.w * max(g.sunDir.y, 0.0) * 0.16) * vec3(0.75, 0.74, 0.72);
        float line = smoothstep(-0.04, 0.10, R.y);
        // a darker band where buildings and trees stand against the sky
        vec3 env = mix(ground, skyColor(vec3(R.x, max(R.y, 0.03), R.z), false) * mix(0.55, 1.0, smoothstep(0.05, 0.45, R.y)), line);
        refl = env * coat * mix(0.4, 1.0, ao) * (1.0 - worn);
        specular += (1.0 - worn) * g.sunColor.rgb * pow(max(dot(n, H), 0.0), 900.0) * 18.0 * sh * g.sunDir.w * ndl;
    }
#endif

    // Player headlights (spot light)
    vec3 head = vec3(0.0);
    if (g.headlightPos.w > 0.1) {
        vec3 toP = vRel - g.headlightPos.xyz;
        float d = length(toP);
        vec3 ld = toP / max(d, 0.001);
        float cone = smoothstep(g.headlightDir.w, g.headlightDir.w + 0.08, dot(ld, g.headlightDir.xyz));
        head = vec3(1.0, 0.92, 0.8) * g.headlightPos.w * cone * max(dot(n, -ld), 0.0) * 60.0 / (d * d + 4.0);
        // glare off wet tarmac
        vec3 hh = normalize(-ld + V);
        specular += vec3(1.0, 0.92, 0.8) * cone * spec * pow(max(dot(n, hh), 0.0), gloss) * (gloss + 8.0) / 8.0 * 1.5 / (d * d * 0.05 + 1.0) * wet;
    }
    // Helicopter searchlight: a hard-edged white pool that follows the player
    if (g.spotPos.w > 0.0 && !indoor) {
        vec3 toP = vRel - g.spotPos.xyz;
        float d = length(toP);
        vec3 ld = toP / max(d, 0.001);
        float cone = smoothstep(g.spotDir.w, g.spotDir.w + 0.006, dot(ld, g.spotDir.xyz));
        head += vec3(0.92, 0.96, 1.0) * cone * max(dot(n, -ld), 0.0) * g.spotPos.w / (d * d * 0.02 + 1.0);
    }
    // Street-light pools at night, matching the lamps placed by the world generator:
    // every 32 m from 12 m along each road edge, alternating sides, arm reaching ~0.8 m inside the kerb.
    vec3 street = vec3(0.0);
    if (mat == MAT_ROAD && vParams.z != 3u && vParams.y == 0u && night > 0.0) {
        float halfW = float(vParams.w) * 0.5;
        float k = max(floor((vUV.y - 12.0) / 32.0 + 0.5), 0.0);
        float sideSign = mod(k, 2.0) > 0.5 ? 1.0 : -1.0;
        vec2 lampUV = vec2(sideSign * (halfW - 0.8), 12.0 + 32.0 * k);
        vec2 dd = vUV - lampUV;
        dd.y = min(abs(dd.y), 14.0); // the pools run into one another: no black gaps
        float d2 = dot(dd, dd) + 52.0; // lamp is ~7.2 m above the road
        street = vec3(1.0, 0.72, 0.42) * night * 70.0 / (d2 * d2 * 0.02 + d2) ;
        // Wet tarmac: mirror-like highlights of the nearest lamps, stretched toward the viewer.
        // Road uv is in metres, so screen-space derivatives give the uv → world frame.
        if (wet > 0.05) {
            float det = determinant(duv);
            if (abs(det) > 1e-8) {
                mat2 inv = inverse(duv);
                vec3 Tu = dpx * inv[0].x + dpy * inv[0].y;
                vec3 Tv = dpx * inv[1].x + dpy * inv[1].y;
                for (int j = -1; j <= 1; j++) {
                    float kk = max(k + float(j), 0.0);
                    float sgn = mod(kk, 2.0) > 0.5 ? 1.0 : -1.0;
                    vec2 luv = vec2(sgn * (halfW - 0.8), 12.0 + 32.0 * kk);
                    vec2 dl = luv - vUV;
                    vec3 lampRel = vRel + Tu * dl.x + Tv * dl.y + vec3(0.0, 7.2, 0.0);
                    vec3 toL = lampRel - vRel;
                    float dist2 = dot(toL, toL);
                    vec3 Lh = normalize(normalize(toL) + V);
                    float glossW = max(gloss, 250.0);
                    float hl = pow(max(dot(n, Lh), 0.0), glossW) * (glossW + 8.0) / 8.0;
                    specular += vec3(1.0, 0.72, 0.42) * night * hl * spec * 9.0 / (dist2 + 20.0) * wet;
                }
            }
        }
        street *= 1.0 - 0.35 * wet; // the water film turns diffuse light into reflections
    }

    if (mat == MAT_ROAD && vParams.z == 3u && vParams.w > 0u && vParams.y == 0u && night > 0.0 && !indoor) { // junctions: lit from their corners
        float hs = max(float(vParams.w) * 0.5, 5.0), r2 = dot(vUV, vUV) / (hs * hs), d2 = 78.0 + 150.0 * r2;
        street = vec3(1.0, 0.72, 0.42) * night * 70.0 / (d2 * d2 * 0.02 + d2) * (1.0 - 0.35 * wet);
    }
    vec3 col = albedo * (sunLight + moonLight + amb + head + street + pointLightAt(vRel, n)) + specular + refl + emissive;
    col = applyFog(col, vRel, -V);
    outColor = vec4(col, 1.0);
}
