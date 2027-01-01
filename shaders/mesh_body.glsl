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
layout(location = 10) flat in vec4 vOwn;
layout(location = 11) flat in vec4 vPat;
layout(location = 12) flat in vec4 vExtra;
layout(location = 13) flat in vec4 vHeld;
#endif
layout(location = 0) out vec4 outColor;
#ifdef RICH
layout(location = 14) in vec4 vBefore;
layout(location = 1) out vec2 outMotion;
layout(location = 2) out vec4 outSurface; // direction, roughness, kind
layout(location = 4) out vec4 outBase;    // root of the colour that bounced light falls on, a = 1: there is any
layout(location = 3) out vec4 outMirror;  // what the sky and the painted surroundings put there as a reflection, and how strong a mirror it is
#endif

const uint MAT_DEFAULT = 0u, MAT_FACADE = 1u, MAT_ROAD = 2u, MAT_TERRAIN = 3u, MAT_GLASS = 4u,
           MAT_EMISSIVE = 5u, MAT_PAINT = 6u, MAT_FOLIAGE = 7u, MAT_SIDEWALK = 8u, MAT_NEON = 9u, MAT_ROOF = 10u, MAT_SIGN = 11u;

#ifdef RAYS
#include "rich_rays.glsl"
#endif
#ifdef CHARACTER
#include "character.glsl"
#endif

#ifndef CHARACTER
layout(set = 0, binding = 14) uniform sampler2D screenMap; // what the screens in the car show (Game::drawCarScreens)
// ---- shops seen through their windows: clothes, goods, food, screens, pictures, services
vec3 shopWall(int trade, float k) {
    if (trade == 0) return mix(vec3(0.80, 0.74, 0.66), vec3(0.74, 0.60, 0.58), k);
    if (trade == 1) return mix(vec3(0.78, 0.76, 0.68), vec3(0.62, 0.72, 0.70), k);
    if (trade == 2) return mix(vec3(0.62, 0.36, 0.22), vec3(0.30, 0.42, 0.38), step(0.5, k));
    if (trade == 3) return mix(vec3(0.20, 0.23, 0.30), vec3(0.30, 0.22, 0.34), k);
    if (trade == 4) return vec3(0.84, 0.82, 0.78);
    return mix(vec3(0.66, 0.78, 0.80), vec3(0.80, 0.80, 0.78), k);
}
vec3 shopColour(vec2 id) { return 0.18 + 0.72 * vec3(hash12(id + 1.7), hash12(id + 4.1), hash12(id + 9.3)); }
float inBox(vec2 p, vec2 c, vec2 h) { vec2 d = abs(p - c); return step(d.x, h.x) * step(d.y, h.y); }
// One wall of the room: x along it, y up it.
vec3 shopRoom(int trade, bool back, float x, float y, float id, vec3 wall) {
    vec3 c = wall * (y < 0.12 ? 0.5 : 0.85);
    if (trade == 0) { // two rails of clothes on hangers, shoes on a shelf above
        float rail = y < 1.15 ? 1.08 : 2.05, top = rail - 0.07, group = floor(x / 0.62), gx = fract(x / 0.62), h = hash12(vec2(group, rail) + id);
        vec3 cloth = shopColour(vec2(group, rail) + id); cloth = mix(vec3(dot(cloth, vec3(0.333))), cloth, 0.55) * (0.50 + 0.22 * sin(x * 78.0) + 0.10 * sin(x * 31.0)); // one colour to a group, in folds
        float sh_ = 0.05 * abs(sin(x * 39.0)); // shoulders on their hangers
        if (gx > 0.05 && gx < 0.95 && y < top - sh_ && y > top - 0.52 - 0.28 * h) c = cloth;
        if (abs(y - rail) < 0.018) c = vec3(0.55);
        if (y > 2.25 && y < 2.42 && fract(x / 0.32) > 0.3) c = shopColour(vec2(floor(x / 0.32), id)) * 0.8;
    } else if (trade == 1) { // shelves; tall fridges with lit doors on the back wall of some
        if (back && hash12(vec2(id, 5.0)) > 0.4 && x > 0.2) {
            float door = fract(x / 0.75); vec2 cell = vec2(floor(x / 0.085), floor(y / 0.36)) + id;
            c = y > 2.15 ? vec3(0.15, 0.32, 0.62) : door < 0.05 || door > 0.95 || y < 0.15 ? vec3(0.12) : vec3(0.75, 0.88, 0.95) * 0.55;
            if (y < 2.1 && y > 0.15 && door > 0.07 && door < 0.93 && fract(y / 0.36) < 0.72 && fract(x / 0.085) > 0.2) c = shopColour(floor(cell / vec2(3.0, 1.0))) * 1.05;
        } else {
            float row = y / 0.42, size = 0.09 + 0.10 * hash12(vec2(floor(row), id)), unit = floor(x / size), h = hash12(vec2(floor(unit / 3.0), floor(row)) + id);
            if (y < 2.1) c = wall * 0.35;
            if (y < 2.1 && fract(row) > 0.08 && fract(row) < 0.35 + 0.5 * h && fract(x / size) > 0.07) c = shopColour(vec2(floor(unit / 3.0), floor(row)) + id) * 0.8;
        }
    } else if (trade == 2) { // a counter with bottles and a menu board behind it, panelling round the sides
        if (y < 0.95) c = wall * 0.55 * (0.8 + 0.2 * step(0.06, fract(x / 0.5)));
        if (back) {
            if (y < 1.08) c = y > 1.02 ? vec3(0.62, 0.52, 0.40) : vec3(0.32, 0.20, 0.13) * (0.85 + 0.15 * step(0.05, fract(x / 0.6)));
            else if (y > 1.95 && y < 2.75) { float slot = fract(x / 1.45), line = fract(y / 0.13); c = slot > 0.06 && slot < 0.94 ? vec3(0.05, 0.06, 0.06) : vec3(0.35, 0.25, 0.16); if (slot > 0.14 && slot < 0.40 + 0.42 * hash12(vec2(floor(x / 1.45), floor(y / 0.13)) + id) && line > 0.35 && line < 0.6 && y > 2.05 && y < 2.65) c = vec3(0.85, 0.80, 0.66); }
            else if (y < 1.85) { float sh = fract((y - 1.12) / 0.37), u = floor(x / 0.1), h = hash12(vec2(u, floor((y - 1.12) / 0.37)) + id); if (sh < 0.05) c = vec3(0.45, 0.33, 0.2); else if (sh < 0.35 + 0.4 * h && abs(fract(x / 0.1) - 0.5) < (sh < 0.4 ? 0.33 : 0.13)) c = mix(vec3(0.16, 0.36, 0.20), vec3(0.62, 0.36, 0.12), hash12(vec2(u, 3.0) + id)); }
        } else if (inBox(vec2(fract(x / 1.6) * 1.6, y), vec2(0.8, 1.65), vec2(0.32, 0.24)) > 0.5) c = shopColour(vec2(floor(x / 1.6), id)) * 0.6;
    } else if (trade == 3) { // rows of screens, all lit
        vec2 g_ = vec2(x / 1.05, (y - 0.95) / 0.68), cell = floor(g_), f = fract(g_);
        if (y > 0.95 && y < 2.3) { if (f.x > 0.06 && f.x < 0.94 && f.y > 0.07 && f.y < 0.93) c = vec3(0.03);
            if (f.x > 0.09 && f.x < 0.91 && f.y > 0.12 && f.y < 0.88) { vec3 a = shopColour(cell + id), b = shopColour(cell + id + 20.0); c = mix(a, b, smoothstep(0.25, 0.75, f.y + 0.25 * sin(f.x * 7.0 + hash12(cell + id) * 6.0 + g.camPos.w * 0.7))) * 1.35; } }
        else if (y < 0.85) c = vec3(0.13, 0.14, 0.17) + (y > 0.80 ? vec3(0.1, 0.45, 0.7) : vec3(0.0));
    } else if (trade == 4) { // pictures, each under its own lamp
        float cell = floor(x / 1.5), f = fract(x / 1.5) * 1.5 - 0.75; vec2 h = vec2(0.28 + 0.26 * hash12(vec2(cell, id)), 0.25 + 0.28 * hash12(vec2(cell, id + 3.0)));
        c *= 0.80 + 0.35 * exp(-f * f * 5.0) * smoothstep(0.6, 2.4, y);
        vec2 p = vec2(f, y - 1.55);
        if (inBox(p, vec2(0.0), h + 0.035) > 0.5) c = vec3(0.10, 0.08, 0.07);
        if (inBox(p, vec2(0.0), h) > 0.5) { vec2 s = p / h; float n = noise2(s * (1.0 + 2.5 * hash12(vec2(cell, 9.0))) + cell * 5.0 + id); c = mix(shopColour(vec2(cell, id)), shopColour(vec2(cell, id + 8.0)), smoothstep(0.42, 0.55, n + 0.25 * s.y)); }
    } else { // tiles; washing machines along the back, mirrors down the sides
        c *= 0.88 + 0.12 * step(0.04, fract(x / 0.3)) * step(0.04, fract(y / 0.3));
        if (back && y < 1.75) { vec2 f = vec2(fract(x / 0.78) - 0.5, fract(y / 0.88) - 0.45) * vec2(0.78, 0.88); float r = length(f);
            c = abs(f.x) > 0.375 ? vec3(0.25) : vec3(0.80, 0.82, 0.84); if (r < 0.25) c = vec3(0.50, 0.53, 0.56); if (r < 0.205) c = mix(vec3(0.07, 0.10, 0.14), shopColour(vec2(floor(x / 0.78), floor(y / 0.88)) + id) * 0.6, step(f.y, -0.03 + 0.05 * sin(f.x * 20.0))); if (f.y > 0.36 && abs(f.x) < 0.3) c = vec3(0.16, 0.18, 0.22); }
        else if (!back && inBox(vec2(fract(x / 1.3) * 1.3, y), vec2(0.65, 1.55), vec2(0.42, 0.50)) > 0.5) c = vec3(0.58, 0.68, 0.72) * (0.75 + 0.3 * fract(x * 0.7 + y * 0.6));
    }
    return c;
}
// Things on the floor half way back, as cut-outs: colour and cover.
vec4 shopFloor(int trade, float x, float y, float id) {
    float cell = floor(x / 1.7), f = fract(x / 1.7) * 1.7 - 0.85, h = hash12(vec2(cell, id));
    if (abs(x) > 2.7 || h < 0.25) return vec4(0.0);
    if (trade == 0) { // a round rail, or a figure wearing the season's best
        if (h > 0.62) { vec2 p = vec2(f, y); float ax = abs(f);
            float torso = y > 1.40 ? 0.205 - 0.9 * max(y - 1.44, 0.0) : mix(0.125, 0.205, smoothstep(1.08, 1.40, y)); if (y < 1.08) torso = mix(0.165, 0.125, smoothstep(0.88, 1.08, y));
            float body = step(0.88, y) * step(y, 1.54) * step(ax, torso) + step(length((p - vec2(0.0, 1.68)) * vec2(1.28, 1.0)), 0.115) + step(ax, 0.045) * step(1.5, y) * step(y, 1.62);
            body += step(0.08, y) * step(y, 0.90) * step(abs(ax - 0.085), mix(0.045, 0.078, y)) + step(0.92, y) * step(y, 1.44) * step(abs(ax - (0.255 - 0.06 * smoothstep(1.2, 1.44, y))), 0.036); // legs, arms
            body = min(body + inBox(p, vec2(0.0, 0.04), vec2(0.22, 0.04)), 1.0);
            return vec4(y > 1.55 || y < 0.12 ? vec3(0.78, 0.74, 0.68) : y > 0.92 ? shopColour(vec2(cell, id)) : shopColour(vec2(cell, id + 2.0)) * 0.6, body); }
        float hang = step(abs(f), 0.52) * step(y, 1.22) * step(0.42 + 0.02 * sin(x * 70.0), y);
        vec3 k = shopColour(vec2(cell, id + 5.0)); k = mix(vec3(dot(k, vec3(0.333))), k, 0.6);
        return vec4(k * (0.55 + 0.25 * sin(x * 70.0)), max(hang, inBox(vec2(f, y), vec2(0.0, 0.2), vec2(0.02, 0.25))));
    }
    if (trade == 1) { float s = step(abs(f), 0.62) * step(y, 1.25), r = y / 0.31; vec2 u = vec2(floor(x / 0.31), floor(r)); return vec4(fract(r) < 0.12 ? vec3(0.45) : shopColour(u + id) * (0.55 + 0.35 * step(0.08, fract(x / 0.103))), s); }
    if (trade == 2) { vec2 p = vec2(f, y); float lamp = inBox(p, vec2(0.0, 2.25), vec2(0.17 - 0.5 * (y - 2.25), 0.12)), cord = inBox(p, vec2(0.0, 2.8), vec2(0.008, 0.45));
        float table = max(inBox(p, vec2(0.0, 0.74), vec2(0.42, 0.022)), inBox(p, vec2(0.0, 0.36), vec2(0.03, 0.37))), chair = max(inBox(vec2(abs(f), y), vec2(0.62, 0.45), vec2(0.17, 0.022)), max(inBox(vec2(abs(f), y), vec2(0.78, 0.66), vec2(0.018, 0.25)), inBox(vec2(abs(abs(f) - 0.62), y), vec2(0.14, 0.22), vec2(0.014, 0.22))));
        return lamp > 0.5 ? vec4(2.2, 1.6, 0.9, 1.0) : vec4(table > 0.5 ? vec3(0.55, 0.38, 0.24) : vec3(0.09), max(max(table, chair), cord)); }
    if (trade == 3) { vec2 p = vec2(f, y); float top = inBox(p, vec2(0.0, 0.92), vec2(0.62, 0.03)), leg = inBox(p, vec2(0.0, 0.45), vec2(0.5, 0.45)), set_ = step(0.95, y) * step(y, 1.10 + 0.10 * hash12(vec2(floor(x / 0.24), id))) * step(0.3, fract(x / 0.24)) * step(abs(f), 0.55);
        return vec4(set_ > 0.5 ? mix(vec3(0.05), shopColour(vec2(floor(x / 0.24), id)) * 1.2, step(0.42, fract(x / 0.24)) * step(1.0, y)) : top > 0.5 ? vec3(0.85) : vec3(0.62, 0.64, 0.68), max(max(top, leg), set_)); }
    if (trade == 4) { vec2 p = vec2(f, y); float plinth = inBox(p, vec2(0.0, 0.5), vec2(0.17, 0.5)), art = step(length((p - vec2(0.02 * sin(y * 30.0), 1.22)) * vec2(1.0, 0.62)), 0.13); return h < 0.6 ? vec4(0.0) : vec4(plinth > 0.5 ? vec3(0.80) : shopColour(vec2(cell, id)) * 0.7, max(plinth, art)); }
    vec2 p = vec2(f, y); float seat = max(max(inBox(p, vec2(0.0, 0.55), vec2(0.27, 0.09)), inBox(p, vec2(0.0, 0.95), vec2(0.22, 0.34))), max(inBox(p, vec2(0.0, 0.25), vec2(0.04, 0.25)), inBox(p, vec2(0.0, 0.03), vec2(0.22, 0.03))));
    return vec4(y < 0.44 ? vec3(0.65) : shopColour(vec2(id, 3.0)) * 0.55, seat);
}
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
#ifndef CHARACTER
    // The ground one pixel covers, and how much of a grain that fine it can still show. Anything finer than a pixel sparkles as the camera turns.
    vec2 pixW = max(abs(dFdx(vRel.xz)), abs(dFdy(vRel.xz))), pixU = max(abs(dFdx(vUV)), abs(dFdy(vUV))); float pix = max(pixW.x, pixW.y);
#define SHOWS(cells) (1.0 - smoothstep(0.30, 0.95, pix * (cells)))
#define STRIPE(d, h) (clamp(((h) - (d)) / max(pixU.x, 0.004) + 0.5, 0.0, 1.0) - clamp((-(h) - (d)) / max(pixU.x, 0.004) + 0.5, 0.0, 1.0))
#endif
    bool fine = g.weatherInfo2.y > 0.5; // the finest detail is left out on phones
    bool leaf = vParams.x == MAT_FOLIAGE && vParams.z != 0u; // normals of leaves follow the crown, not the card
    if (!gl_FrontFacing && !leaf) n = -n;
    vec3 world = vRel + g.camPos.xyz;
    // derivatives up front (uniform control flow): road uv → world frame for wet reflections
    vec3 dpx = dFdx(world), dpy = dFdy(world);
    mat2 duv = mat2(dFdx(vUV), dFdy(vUV));
    vec3 nx_ = dFdx(vNormal), ny_ = dFdy(vNormal); float bend = min(0.5 * (dot(nx_, nx_) + dot(ny_, ny_)), 0.18), chrome = 0.0; // how far the surface turns within a pixel; bright trim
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
        // four window shapes to each style, by the building's seed: the same numbers as windowShape() in facades.inl
        uint shape = vParams.w & 3u;
        vec4 widths = style == 1u ? vec4(1.6, 1.4, 2.1, 1.8) : style == 2u ? vec4(2.2, 2.8, 1.8, 3.2) : style == 3u ? vec4(3.0, 2.0, 4.0, 1.5) : vec4(2.2, 1.7, 3.0, 2.6);
        float winW = widths[shape], lo = vec4(0.25, 0.20, 0.30, 0.08)[shape];
        vec2 cell = vec2(vUV.x / winW, vUV.y / floorH);
        vec2 f = fract(cell);
        vec2 id = floor(cell);
        float frameX = style == 3u ? 0.04 : vec4(0.16, 0.24, 0.09, 0.20)[shape];
        float isWin = step(frameX, f.x) * step(f.x, 1.0 - frameX) * step(lo, f.y) * step(f.y, 0.88);
        if (vUV.y < 3.6 && style != 3u) isWin *= 0.0; // ground floor handled by storefront band
        if (abs(n.y) > 0.5) isWin = 0.0;
        float seed = float(vParams.w);
        float r = hash12(id + seed * 7.13);
        // the wall itself: render with a grain, rain streaks under the sills, damp near the ground, a line at each floor
        float wallK = 1.0 - smoothstep(12.0, 70.0, camDist), farK = 1.0 - smoothstep(120.0, 420.0, camDist);
        if (abs(n.y) < 0.5) {
            float streak = farK > 0.0 && f.y < 0.30 ? noise2(vec2(vUV.x * 2.6 + seed, vUV.y * 0.16)) * 0.6 + noise2(vec2(vUV.x * 7.3, vUV.y * 0.31 + seed)) * 0.4 : 0.0;
            albedo *= 0.80 + 0.15 * noise2(vUV * 0.21 + seed) + 0.10 * (wallK > 0.0 ? noise2(vUV * vec2(33.0, 37.0)) * wallK : 0.0);
            albedo *= 1.0 - 0.26 * smoothstep(0.50, 0.85, streak) * smoothstep(lo + 0.05, 0.0, f.y) * farK;
            albedo *= 1.0 - 0.22 * smoothstep(1.3, 0.0, vUV.y);
            if (style != 3u) {
                float inX = step(frameX - 0.035, f.x) * step(f.x, 1.035 - frameX);
                float sill = inX * step(lo - 0.035, f.y) * step(f.y, lo), shade = inX * smoothstep(lo - 0.12, lo - 0.035, f.y) * step(f.y, lo - 0.035);
                albedo *= 1.0 + (0.28 * sill - 0.30 * shade) * farK * step(3.6, vUV.y);
                albedo *= 1.0 - 0.16 * step(0.97, f.y) * farK;
            }
        }
        vec3 glass = mix(vec3(0.05, 0.08, 0.12), vec3(0.25, 0.35, 0.45), r * 0.5);
        // set back in the wall: the reveal shades the top and one side, a bar splits the pane, curtains hang in some
        vec2 g01 = vec2((f.x - frameX) / (1.0 - 2.0 * frameX), (f.y - lo) / (0.88 - lo));
        float side = dot(g.sunDir.xz, vec2(n.z, -n.x)) > 0.0 ? 1.0 - g01.x : g01.x;
        float reveal = style == 3u ? 1.0 : mix(1.0, smoothstep(0.0, 0.16, 1.0 - g01.y) * 0.65 + 0.35, farK) * mix(1.0, smoothstep(0.0, 0.09, side) * 0.5 + 0.5, farK);
        float barW = 0.012 + camDist * 0.0004, bar = (1.0 - smoothstep(barW, barW * 1.6, abs(g01.x - 0.5))) * farK;
        float curtain = step(0.52, hash12(id + 23.0)) * step(style == 3u ? 2.0 : 0.62 - 0.35 * hash12(id + 29.0), abs(g01.x - 0.5) * 2.0);
        glass = mix(glass, vec3(0.30, 0.28, 0.25) * (0.88 + 0.12 * sin(g01.x * 70.0 + 2.0 * sin(g01.x * 17.0)) * wallK), curtain * 0.42);
        glass = mix(glass, vec3(0.50), bar * 0.8) * reveal;
        albedo = mix(albedo, glass, isWin);
        spec = mix(0.04, 0.6, isWin); gloss = mix(8.0, 96.0, isWin);
        float lit = step(style == 3u ? 0.66 : 0.72, hash12(id * 1.7 + seed)) * night; // most people are out or asleep
        vec3 warm = mix(vec3(1.0, 0.75, 0.45), vec3(0.75, 0.85, 1.0), hash12(id + 3.1));
        // fake interior: brighter ceiling light near the top of the pane, blinds on some windows
        float blind = hash12(id + 17.0) > 0.7 ? 0.35 + 0.65 * step(0.5, fract(f.y * 14.0)) : 1.0;
        float interior = mix(0.55, 1.0, smoothstep(lo, 0.88, f.y)) * blind;
        // rooms behind the glass: where the view through the pane lands on a back wall, side wall, floor or ceiling
        vec3 tan_ = normalize(vec3(n.z, 0.0, -n.x) + vec3(1e-5, 0.0, 0.0));
        float along = duv[0].x * dot(dpx, tan_) + duv[1].x * dot(dpy, tan_);
        vec3 into = vec3(dot(-V, tan_) * (along < 0.0 ? -1.0 : 1.0), -V.y, max(dot(-V, -n), 0.05));
        float farOff = smoothstep(35.0, 90.0, length(vRel));
        float peek = fine && lit == 0.0 && farOff < 1.0 ? (1.0 - night) * (1.0 - farOff) * (1.0 - curtain * 0.8) * (1.0 - bar) : 0.0; // by day the room is a dim shape behind the glass
        if ((lit > 0.0 || peek > 0.0) && isWin > 0.0) {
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
            if (peek > 0.0) { // furniture in its own color, a picture on the wall, and what the window lets in
                vec3 room = mix(vec3(0.62, 0.58, 0.52), vec3(0.50, 0.58, 0.62), hash12(id + 41.0)); if (into.y < 0.0 && tt == abs(ty)) room = vec3(0.34, 0.25, 0.17); if (furn > 0.5) room = 0.15 + 0.5 * vec3(hash12(id + 51.0), hash12(id + 53.0), hash12(id + 57.0));
                if (tt == tz && abs(at.x - 0.4 * winW * (hash12(id + 61.0) - 0.5)) < 0.45 && abs(at.y - 1.75) < 0.32) room = 0.2 + 0.6 * vec3(hash12(id + 63.0), hash12(id + 67.0), hash12(id + 71.0));
                emissive += room * shade * blind * peek * isWin * 0.16 * into.z;
            }
        }
        emissive += warm * isWin * lit * interior * (0.16 + 0.55 * hash12(id + 9.0) * hash12(id + 11.0));
        // Storefront band on ground floor: big glass, lit at night.
        if (vUV.y < 3.6 && style != 3u && abs(n.y) < 0.5) {
            float sf = step(0.6, vUV.y) * step(vUV.y, 3.0) * step(0.08, fract(vUV.x / 6.0)) * step(fract(vUV.x / 6.0), 0.92);
            albedo = mix(albedo * 0.8, vec3(0.06, 0.08, 0.1), sf);
            spec = mix(spec, 0.5, sf);
            float shop = floor(vUV.x / 6.0), kind = hash12(vec2(shop, seed) * 1.31 + 5.0), open = style == 5u ? 1.0 : step(0.3, hash12(floor(vec2(vUV.x / 6.0, seed)))); // 5: a restaurant all along
            float glow = fine ? mix(0.30, 1.0, night) : night; // by day the shop is only a dim shape behind the glass
            if (sf * glow * open > 0.0 && (night > 0.0 || farOff < 1.0)) { // a shop floor: shelves of goods along the back and sides, strip lights
                vec3 q = vec3((fract(vUV.x / 6.0) - 0.5) * 6.0, vUV.y, 0.0);
                float tx = (sign(into.x) * 2.9 - q.x) / (abs(into.x) < 1e-3 ? 1e-3 : into.x), tz = 4.5 / into.z;
                float ty = ((into.y > 0.0 ? 3.2 : 0.05) - q.y) / (abs(into.y) < 1e-3 ? 1e-3 : into.y);
                float tt = min(min(abs(tx), abs(ty)), tz);
                vec3 at = q + into * tt, c;
                int bay = int(shop), trade = style == 5u ? 2 : (bay * 5 + bay / 3 * 2 + int(vParams.w)) % 6; // shopTrade() in facades.inl
                vec3 wall = shopWall(trade, kind);
                if (tt == abs(ty)) {
                    float lamp = smoothstep(0.30, 0.20, abs(fract(at.x / 2.0) - 0.5) * 2.0) * step(0.15, fract(at.z / 1.5));
                    vec3 floor_ = trade == 0 || trade == 2 || trade == 4 ? vec3(0.42, 0.29, 0.18) * (0.75 + 0.35 * hash12(vec2(floor(at.x / 0.14), floor(at.z / 1.3 + hash12(vec2(floor(at.x / 0.14), 2.0))))))
                                                                         : wall * mix(0.40, 0.30, step(0.5, fract((floor(at.x / 0.6) + floor(at.z / 0.6)) * 0.5)));
                    c = into.y > 0.0 ? vec3(0.45) + lamp * vec3(1.5, 1.45, 1.3) : floor_;
                } else c = shopRoom(trade, tt == tz, tt == tz ? at.x : at.z, at.y, shop * 7.0 + seed, wall) * (tt == tz ? 0.9 : 0.75);
                if (farOff < 1.0) { // what stands on the floor, half way back
                    float tm = 1.9 / into.z; vec3 m = q + into * tm;
                    if (tm < tt && m.y > 0.0) { vec4 thing = shopFloor(trade, m.x, m.y, shop * 3.0 + seed); c = mix(c, thing.rgb, thing.a); if (thing.a > 0.5) at.z = 1.9; }
                }
                c *= mix(1.1, 0.65, clamp(at.z / 4.5, 0.0, 1.0));
                emissive += mix(c, wall * 0.55, farOff) * vec3(1.0, 0.90, 0.74) * 0.36 * sf * glow * mix(1.0 - farOff, 1.0, night);
            }
        }
    } else if (mat == MAT_ROAD) {
        // uv.x = metres across (centre 0), uv.y = metres along. style: 0 street, 1 avenue, 2 highway, 3 plain/intersection
        // Asphalt: dark binder with pale stones up close, broad worn patches, the odd repair, cracks sealed with tar.
        float nearK = 1.0 - smoothstep(6.0, 28.0, camDist), midK = 1.0 - smoothstep(60.0, 160.0, camDist);
        float broad = noise2(world.xz * 0.11) * 0.6 + noise2(world.xz * 0.37 + 5.0) * 0.4;
        float tone = 0.112 + 0.040 * broad;
        float stone = nearK > 0.0 ? (fine ? 0.5 + (noise2(world.xz * 41.0) - 0.5) * 0.6 * SHOWS(41.0) + (noise2(world.xz * 97.0) - 0.5) * 0.4 * SHOWS(97.0) : 0.5 + (noise2(world.xz * 53.0) - 0.5) * SHOWS(53.0)) : 0.5;
        tone *= 1.0 + (stone - 0.5) * 0.85 * nearK;
        float tar = 0.0; // black and a little shiny: seams, patches and rubber
        float wornK = fine ? midK : 1.0 - smoothstep(30.0, 60.0, camDist);
        if ((vParams.z < 3u || vParams.z == 5u) && wornK > 0.0) {
            float hw = float(vParams.w) * 0.5, x = vUV.x, y = vUV.y, aa = 0.015 + camDist * 0.0013;
            // Trenches dug and filled across a lane, and squares cut out round a pipe: newer tarmac inside a line of tar
            float cell = floor(y / 17.0), h1 = hash12(vec2(cell, hw + floor(world.x / 400.0) * 7.0 + 1.0)), h2 = fract(h1 * 37.7), h3 = fract(h1 * 91.3);
            float dy = abs(y - (cell + 0.3 + 0.4 * h3) * 17.0);
            if (h1 < 0.52 && dy < 3.6) {
                vec2 ph = h1 < 0.22 ? vec2(1.5 + 2.0 * h3, 0.45) : vec2(0.7 + 0.6 * h2, 0.9 + 2.4 * h3);
                float pd = max(abs(x - (h2 - 0.5) * (hw * 2.0 - 3.0)) - ph.x, dy - ph.y) + 0.025 * sin(x * 5.3 + y * 3.7);
                tone *= 1.0 - wornK * 0.34 * (1.0 - smoothstep(-aa, aa, pd));
                tar = (1.0 - smoothstep(0.03, 0.03 + aa, abs(pd))) * 0.55;
            }
            // Cracks run along the joint between lanes and straight across every so often; most have been sealed with a wavering line of tar
            float off = abs(x) - hw * 0.52;
            if (abs(off) < 0.5 && sin(y * 0.071 + 2.0 * sin(y * 0.029 + sign(x) * 2.0)) > 0.15) {
                float wob = 0.26 * sin(y * 0.37 + 2.1 * sin(y * 0.13)) + 0.10 * sin(y * 1.31 + 3.0) + 0.035 * sin(y * 6.1 + 2.0 * sin(y * 2.3));
                tar = max(tar, (1.0 - smoothstep(0.018, 0.018 + aa, abs(off - wob))) * 0.5);
            }
            float cy = floor(y / 9.0), h4 = hash12(vec2(cy, 2.0 + hw)), ya = y - (cy + 0.2 + 0.6 * h4) * 9.0;
            if (abs(ya) < 0.7 && fract(h4 * 53.1) > 0.45 && x * (fract(h4 * 17.9) - 0.5) < fract(h4 * 71.7) * hw * 0.4) {
                float wob = 0.45 * sin(x * 0.6 + cy * 1.7) + 0.10 * sin(x * 2.9 + cy * 3.1) + 0.03 * sin(x * 8.7);
                tar = max(tar, (1.0 - smoothstep(0.018, 0.018 + aa, abs(ya - wob))) * 0.5);
            }
            // Rubber: pairs of streaks where someone braked hard or left in a hurry
            float sc = floor(y / 31.0), s1 = hash12(vec2(sc, 21.0 + hw)), sl = y / 31.0 - sc;
            if (fract(s1 * 17.3) > 0.62 && sl > 0.12 && sl < 0.62) {
                float lane = (s1 > 0.5 ? 1.0 : -1.0) * (hw > 8.0 ? 1.9 : hw * 0.4) + sl * sl * (fract(s1 * 43.1) - 0.5) * 2.2;
                float skid = (1.0 - smoothstep(0.07, 0.13 + aa, abs(abs(x - lane) - 0.76))) * smoothstep(0.12, 0.3, sl) * (1.0 - smoothstep(0.45, 0.62, sl));
                if (skid > 0.0) tone *= 1.0 - 0.42 * skid * (0.55 + 0.45 * noise2(vec2(x * 24.0, y * 0.6))) * wornK;
            }
            tar *= wornK; tone *= 1.0 - tar;
        }
        albedo = tone * vec3(1.0, 0.955, 0.905); // bleached by the sun
        uint style = vParams.z;
        float halfW = float(vParams.w) * 0.5;
        float ax = abs(vUV.x);
        float line = 0.0; vec3 lineCol = vec3(0.9);
        if (style != 3u && style != 5u) {
            if (style == 4u) { line = 1.0; lineCol = vec3(0.92); } // stop lines and crossings
            else if (style == 0u) { line = STRIPE(ax, 0.1) * step(fract(vUV.y / 6.0), 0.5); lineCol = vec3(0.95, 0.95, 0.9); }
            else { line = STRIPE(abs(ax - 0.2), 0.08); lineCol = vec3(0.95, 0.75, 0.15); }
            float edge = STRIPE(abs(ax - (halfW - 0.6)), 0.08);
            if (style != 4u) line = max(line, edge);
            if (style >= 1u && style != 4u) {
                bool turning = halfW == 10.0; // avenues: two lanes a side and one in the middle to turn left from, solid yellow outside, broken inside
                if (turning) { line = max(STRIPE(abs(ax - 1.85), 0.06), STRIPE(abs(ax - 1.6), 0.06) * step(fract(vUV.y / 9.0), 0.4)); lineCol = vec3(0.95, 0.75, 0.15); float side_ = STRIPE(abs(ax - 8.85), 0.08); if (ax > 4.0) { line = side_; lineCol = vec3(0.9); } }
                float lane = STRIPE(abs(ax - (turning ? 5.35 : halfW * 0.5)), 0.07) * step(fract(vUV.y / 9.0), 0.4);
                line = max(line, lane);
            }
        }
        if ((style < 3u || style == 5u) && midK > 0.0) { // where the wheels run is polished and paler, the middle of each lane carries drips of oil
            float laneW = style == 0u || style == 5u ? halfW : halfW * 0.5, lx = fract(ax / laneW) * laneW - laneW * 0.5;
            float track = exp(-pow((abs(lx) - 0.78) * 2.4, 2.0)), oil = exp(-lx * lx * 5.0);
            albedo *= 1.0 + (0.16 * track - 0.20 * oil * (0.5 + 0.5 * noise2(vec2(ax * 2.0, vUV.y * 0.23)))) * midK;
            albedo *= 1.0 - 0.22 * smoothstep(0.9, 0.0, halfW - ax); // grime in the gutter
        }
        if (line > 0.0) {
            float wear = nearK > 0.0 ? mix(0.62, smoothstep(0.24, 0.62, noise2(world.xz * 5.1) * 0.6 + stone * 0.4), nearK * 0.75) : 0.62;
            wear *= 1.0 - 0.60 * smoothstep(0.50, 0.72, noise2(world.xz * 0.23 + 60.0)) - 0.35 * tar; // whole stretches have all but gone
            albedo = mix(albedo, lineCol * 0.72, line * mix(0.8, wear, 0.9));
        }
        spec = 0.05 + tar * 0.10 + wet * 0.5; gloss = 24.0 + wet * 100.0;
    } else if (mat == MAT_TERRAIN) {
        float nearK = 1.0 - smoothstep(8.0, 45.0, camDist);
        float veg = smoothstep(-0.02, 0.03, albedo.g - albedo.r); // grass, against sand and rock
        if (veg > 0.0 && !fine) { // phones: the same lawn from four or five looks instead of ten
            float broad = noise2(world.xz * 0.075 + 20.0), clump = noise2(world.xz * 0.31) * 0.35 + noise2(world.xz * 1.9) * 0.65;
            float dry = smoothstep(0.36, 0.70, broad * 0.6 + clump * 0.4);
            vec3 grass = mix(albedo, vec3(0.255, 0.200, 0.085), dry * 0.72) * (0.62 + 0.62 * clump);
            if (nearK > 0.0) {
                float blades = noise2(world.xz * vec2(38.0, 17.0));
                if (nearK > 0.5) blades = mix(blades, noise2(world.xz * vec2(23.0, 61.0)), 0.5 * smoothstep(0.5, 0.7, nearK));
                grass *= 1.0 + (blades - 0.5) * 1.25 * nearK;
            }
            grass = mix(grass, vec3(0.110, 0.077, 0.048), smoothstep(0.70, 0.90, (1.0 - broad) * 0.8 + clump * 0.2) * 0.55);
            albedo = mix(albedo * 0.97, grass, veg);
        } else if (veg > 0.0) {
            float nn = noise2(world.xz * 0.35) * 0.5 + noise2(world.xz * 2.1) * 0.25 + noise2(world.xz * 0.04) * 0.5;
            // clumps, dry patches and bare soil, and up close the dark between the blades
            float clump = noise2(world.xz * 0.9) * 0.55 + noise2(world.xz * 4.3) * 0.45;
            float dry = smoothstep(0.36, 0.70, noise2(world.xz * 0.075 + 20.0) * 0.6 + noise2(world.xz * 0.31) * 0.4);
            vec3 grass = mix(albedo, vec3(0.255, 0.200, 0.085), dry * 0.72) * (0.62 + 0.62 * clump);
            float blades = nearK > 0.0 ? noise2(world.xz * vec2(38.0, 17.0)) * 0.5 + noise2(world.xz * vec2(23.0, 61.0)) * 0.5 : 0.5;
            grass *= 1.0 + (blades - 0.5) * 1.25 * nearK;
            float soil = smoothstep(0.70, 0.84, noise2(world.xz * 0.19 + 9.0) * 0.7 + clump * 0.3);
            grass = mix(grass, vec3(0.115, 0.080, 0.050) * (0.7 + 0.6 * blades), soil * 0.65);
            albedo = mix(albedo * (0.8 + 0.35 * nn), grass, veg);
        } else {
            float nn = noise2(world.xz * 0.35) * 0.5 + (fine ? noise2(world.xz * 2.1) : 0.5) * 0.25 + noise2(world.xz * 0.04) * 0.5;
            float ripple = sin(world.x * 5.0 + world.z * 2.2 + noise2(world.xz * 0.6) * 9.0) * 0.5 + 0.5;
            float dryS = smoothstep(0.5, 1.3, world.y) * smoothstep(0.02, 0.10, albedo.r - albedo.b) * smoothstep(0.45, 0.62, albedo.r); // loose sand above the tide line
            albedo *= 0.74 + 0.24 * nn + (nearK > 0.0 ? (ripple * 0.10 * (1.0 - 0.8 * dryS) + (noise2(world.xz * 31.0) - 0.5) * 0.24) * nearK : 0.0);
            if (dryS > 0.0) { // trodden all over: hollows the size of a foot, so that a low sun draws every one of them
                float mid = 1.0 - smoothstep(25.0, 90.0, camDist); vec2 q = world.xz * 2.7 + noise2(world.xz * 0.8) * 1.5; const float e = 0.12;
                float a0 = noise2(q), ax = noise2(q + vec2(e, 0.0)), az = noise2(q + vec2(0.0, e)); vec2 grad = vec2(ax - a0, az - a0) / e;
                if (fine && nearK > 0.0) { vec2 q2 = world.xz * 7.3 + 31.0; float b0 = noise2(q2); grad += nearK * 0.45 * vec2(noise2(q2 + vec2(e, 0.0)) - b0, noise2(q2 + vec2(0.0, e)) - b0) / e; }
                n = normalize(n - vec3(grad.x, 0.0, grad.y) * 0.48 * dryS * mid);
                ao *= 1.0 - 0.10 * dryS * mid * smoothstep(0.55, 0.15, a0);
            }
        }
    } else if (mat == MAT_SIDEWALK) {
        // poured slabs: each a little different, dark joints, a brushed grain, chewing gum and leaks
        float nearK = 1.0 - smoothstep(8.0, 40.0, camDist);
        vec2 sq = world.xz / 1.5, tile = fract(sq), e0 = min(tile, 1.0 - tile) * 1.5;
        float wide = 0.012 + camDist * 0.0016, joint = 1.0 - smoothstep(wide * 0.5, wide * 1.5, min(e0.x, e0.y));
        float slab = hash12(floor(sq)), grit = nearK > 0.0 ? (fine ? 0.5 + (noise2(world.xz * 53.0) - 0.5) * 0.6 * SHOWS(53.0) + (noise2(world.xz * 21.0) - 0.5) * 0.4 * SHOWS(21.0) : 0.5 + (noise2(world.xz * 37.0) - 0.5) * SHOWS(37.0)) : 0.5;
        float stain = smoothstep(0.55, 0.85, noise2(world.xz * 0.45) * 0.6 + noise2(world.xz * 1.7) * 0.4);
        albedo *= vec3(0.80, 0.785, 0.75) * (0.84 + 0.15 * slab) * (1.0 + (grit - 0.5) * 0.34 * nearK) * (1.0 - 0.24 * stain);
        albedo *= 1.0 - joint * 0.50 * (0.012 / wide * 0.7 + 0.3);
        vec2 gc = floor(world.xz * 1.9); vec2 gf = fract(world.xz * 1.9) - 0.25 - 0.5 * vec2(hash12(gc), hash12(gc + 7.0));
        albedo *= 1.0 - 0.45 * step(0.80, hash12(gc + 3.0)) * step(dot(gf, gf), 0.0045) * nearK;
        spec = 0.04 + wet * 0.3;
    } else if (mat == MAT_GLASS) {
        spec = 0.8; gloss = 128.0;
    } else if (mat == MAT_PAINT) {
        spec = 0.5; gloss = 64.0;
        // metal flakes in the base coat: a fine sparkle up close, and the colour deepens toward the edges
        uint own = uint(max(vInst.w, 0.0) + 0.5) >> 11u, coat = 0u; // Vehicle::livery; metallic, gloss, matte, pearl
        if (own != 0u && (uint(vInst.w + 0.5) & 1024u) != 0u) {
            const vec3 SECOND[8] = vec3[8](vec3(0.85), vec3(0.012), vec3(0.42, 0.43, 0.45), vec3(0.72, 0.62, 0.42), vec3(0.42, 0.02, 0.02), vec3(0.02, 0.05, 0.20), vec3(0.55, 0.22, 0.02), vec3(0.03, 0.03, 0.035));
            coat = (own >> 9u) & 3u;
            uint scheme = own & 7u; vec3 second = SECOND[(own >> 6u) & 7u];
            if (length(second - vColor.rgb) < 0.25) second = dot(vColor.rgb, vec3(0.33)) > 0.2 ? vec3(0.012) : vec3(0.8);
            float px = max(camDist * 0.0008, 0.002), ax = abs(vLocal.x), part = 0.0;
            if (scheme == 1u || scheme == 5u) part = smoothstep(-px, px, vLocal.y - 0.20);
            if (scheme == 3u || scheme == 5u) part = max(part, smoothstep(-px, px, -0.17 - vLocal.y));
            if (scheme == 2u) part = smoothstep(px, -px, abs(ax - 0.20) - 0.105);
            if (scheme == 4u) part = smoothstep(px, -px, abs(vLocal.y + 0.06 - vLocal.z * 0.012) - 0.045) * step(0.55, ax) + smoothstep(px, -px, abs(vLocal.y + 0.14 - vLocal.z * 0.012) - 0.012) * step(0.55, ax);
            albedo = mix(albedo, second, clamp(part, 0.0, 1.0));
            float grime = float((own >> 3u) & 7u) / 7.0;
            if (grime > 0.0) {
                float g_ = grime * (0.25 + 0.75 * smoothstep(0.15, -0.55, vLocal.y)) * (0.55 + 0.45 * (camDist < 40.0 ? noise2(vLocal.zy * vec2(3.0, 9.0) + vLocal.x) : 0.5));
                albedo = mix(albedo, vec3(0.17, 0.14, 0.10), g_ * 0.75); worn = max(worn, g_ * 0.8);
            }
        }
        float face = max(dot(n, V), 0.0);
        if (coat == 1u) { spec = 0.75; gloss = 160.0; }
        else if (coat == 2u) { spec = 0.05; gloss = 8.0; worn = max(worn, 0.9); }
        else if (coat == 3u) { albedo = mix(albedo * 1.12, albedo.gbr * 0.7 + albedo * 0.35, pow(1.0 - face, 1.4)); spec = 0.7; gloss = 110.0; }
        if (camDist < 9.0 && (coat & 1u) == 0u && coat != 2u) albedo *= 1.0 + (hash12(floor(vLocal.xz * 900.0) + floor(vLocal.y * 900.0)) - 0.5) * 0.10 * (1.0 - camDist / 9.0);
        bool trim_ = vParams.w == 3u && vParams.z != 77u && !cabin; // bright trim: brushed, a broad calm sheen and no little picture of the street
        if (trim_) { chrome = 1.0; albedo *= 0.62; }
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
        else if (kind == 5u) { spec = 0.20; gloss = 14.0; albedo *= 0.55; albedo *= 0.94 + 0.12 * noise2(vec2(vLocal.x * 20.0, vLocal.y * 700.0)) * near; }
        else if (kind == 6u) { spec = 0.55; gloss = 160.0; }
        else if (kind == 8u) { albedo = vec3(0.0); }
        else if (kind == 9u) { albedo *= 0.80 + 0.40 * mix(0.5, noise2(q * 300.0) * 0.5 + noise2(q * 37.0) * 0.5, near); albedo += albedo * pow(1.0 - max(dot(n, -normalize(vRel)), 0.0), 3.0) * 0.9; spec = 0.0; } // suede: a nap that catches the light at the edges
        else if (kind == 10u) { // quilted leather: puffed diamonds between sunk seams
            vec2 d = vec2(vUV.x + vUV.y, vUV.x - vUV.y) / 0.062, f = abs(fract(d) - 0.5) * 2.0; float m = max(f.x, f.y), aa = clamp(camDist * 0.05, 0.03, 0.4);
            float far = smoothstep(2.0, 5.0, camDist); albedo *= mix(mix(1.10 - 0.30 * m * m, 0.42, smoothstep(0.93 - aa, 0.95, m)), 0.90, far) * (0.95 + 0.10 * noise2(q * 240.0) * near); spec = 0.22; gloss = 36.0;
        }
        else if (kind == 11u) { // rows of small holes
            vec2 d = vUV / 0.0085; d.x += 0.5 * mod(floor(d.y), 2.0); float r = length(fract(d) - 0.5);
            albedo *= mix(0.88, 1.0 - 0.75 * (1.0 - smoothstep(0.17, 0.27, r)), 1.0 - smoothstep(0.6, 1.6, camDist)); spec = 0.18; gloss = 30.0;
        }
        else if (kind == 12u) { spec = 0.75; gloss = 220.0; } // piano black
        else { vec2 w = floor(q * 210.0); float tw = mod(w.x + w.y, 2.0); albedo *= mix(1.0, 0.55 + 0.9 * tw, near); spec = 0.5; gloss = 120.0; }
    } else if (mat == MAT_DEFAULT && vParams.z == 7u) { // bark
        float k = 1.0 - smoothstep(14.0, 40.0, camDist);
        if (k > 0.0) {
            float turn = vLocal.x + vLocal.z * 0.8;
            if (vParams.w == 1u && albedo.g < albedo.r) { // a palm: thin scars where leaves have dropped off, unevenly spaced and never quite level
                float at = vUV.y / 0.135 + 0.45 * noise2(vec2(vUV.y * 1.7, 3.0)) + 0.22 * noise2(vec2(turn * 6.0, vUV.y * 2.0));
                float f = fract(at), w = clamp(camDist * 0.012, 0.06, 0.45);
                float scar = (1.0 - smoothstep(0.10, 0.10 + w, f)) + smoothstep(1.0 - w, 1.0, f);
                albedo *= 1.0 + k * (0.16 * (hash12(vec2(floor(at), 5.0)) - 0.5) - 0.34 * min(scar, 1.0) * (0.10 / max(w, 0.10) * 0.6 + 0.4));
            }
            albedo *= 1.0 + k * 0.42 * (noise2(vec2(turn * 34.0, vUV.y * 3.1)) - 0.5); // fibres
        }
        albedo *= 0.86 + 0.28 * noise2(vec2(vLocal.x + world.x * 0.13, world.y * 0.9)); // weather and lichen
    } else if (mat == MAT_DEFAULT && vParams.z >= 30u && vParams.z <= 33u) { // the lining of the tunnel (world/islands.inl): vUV = metres along, metres up
        float k = 1.0 - smoothstep(14.0, 55.0, camDist), px = 0.004 + camDist * 0.0016; uint st = vParams.z; vec2 q = vUV;
        float streak = noise2(vec2(q.x * 2.3, q.y * 0.28)) * 0.6 + noise2(vec2(q.x * 0.37, q.y * 0.6) + 5.0) * 0.4; // dirt runs down
        if (st == 31u) { // glazed tiles, washed now and then: dull at the foot, streaked from the top, a course of turquoise
            vec2 c = q / vec2(0.30, 0.15); vec2 f = abs(fract(c) - 0.5);
            float band = step(abs(q.y - 2.62), 0.15);
            albedo = mix(albedo, vec3(0.10, 0.36, 0.36), band);
            albedo *= 1.0 + 0.10 * k * (hash12(floor(c)) - 0.5);
            albedo *= 1.0 - 0.40 * k * smoothstep(0.5 - 0.02 - px * 2.0, 0.5, max(f.x, f.y));
            float foul = clamp(0.62 * exp(-(q.y - 0.9) * 2.2) + 0.50 * smoothstep(0.42, 0.85, streak) * smoothstep(1.2, 3.2, q.y) + 0.12, 0.0, 1.0);
            albedo = mix(albedo, albedo * vec3(0.40, 0.37, 0.32), foul);
            albedo *= 1.0 - 0.45 * (1.0 - smoothstep(0.02, 0.02 + px, abs(fract(q.x / 5.0) - 0.5) * 5.0)) ; // joint between panels
            spec = 0.45 * (1.0 - 0.7 * foul); gloss = 60.0;
        } else if (st == 30u) { // the walkway's face: rubber marks, and stripes along its edge
            float stripe = step(0.5, fract((q.x + q.y) / 0.9)), edge = step(0.70, q.y);
            albedo = mix(albedo, mix(vec3(0.045), vec3(0.62, 0.44, 0.06), stripe), edge * (0.75 + 0.25 * streak));
            albedo *= 0.62 + 0.5 * streak; albedo *= 1.0 - 0.55 * smoothstep(0.55, 0.75, noise2(vec2(q.x * 0.22, q.y * 9.0))) * (1.0 - edge);
        } else { // bare concrete, blackest in the crown where the exhaust collects
            float soot = st == 33u ? 0.50 + 0.22 * noise2(vec2(q.x * 0.21, q.y * 1.1)) + 0.10 * cos(q.y * 1.7) : smoothstep(2.8, 5.0, q.y) * (0.40 + 0.35 * streak);
            albedo *= 1.0 - clamp(soot, 0.0, 0.85); albedo *= 0.88 + 0.24 * noise2(q * 1.7);
            if (st == 33u) albedo *= 1.0 - 0.30 * k * (1.0 - smoothstep(0.01, 0.01 + px, abs(fract(q.x / 2.5) - 0.5) * 2.5)); // shuttering
        }
    } else if (mat == MAT_DEFAULT && vParams.z >= 20u && vParams.z <= 24u) { // houses and yards (world/neighborhood.inl)
        float a = abs(n.x) > abs(n.z) ? world.z : world.x, k = 1.0 - smoothstep(18.0, 60.0, camDist), px = 0.004 + camDist * 0.0014; uint st = vParams.z;
        float dirt = noise2(vec2(a * 0.7, world.y * 0.45) + 3.0) * 0.65 + noise2(vec2(a * 5.0, world.y * 0.8)) * 0.35; // rain draws it downwards
        if (st == 20u) { // boards side by side, each its own grey-brown, a few with a knot or the grain raised
            float b = a / 0.145, id = floor(b), f = fract(b), h = hash12(vec2(id, 7.0));
            albedo *= mix(1.0, 0.70 + 0.52 * h, 0.35 + 0.65 * k) * (0.80 + 0.35 * dirt);
            albedo *= 1.0 - 0.72 * k * (1.0 - smoothstep(0.03, 0.03 + px * 7.0, min(f, 1.0 - f)));
            if (fine) albedo *= 1.0 + 0.30 * k * (noise2(vec2(a * 60.0, world.y * 2.3 + h * 40.0)) - 0.5);
            spec = 0.02;
        } else if (st == 21u) { // clapboard: a shadow under every course
            float f = fract(world.y / 0.17); albedo *= (0.90 + 0.12 * f * k) * (1.0 - 0.38 * k * (1.0 - smoothstep(0.05, 0.05 + px * 6.0, f))) * (0.78 + 0.30 * dirt);
            spec = 0.03;
        } else if (st == 22u) { // rough plaster, stained, with patches where it was painted over
            float patch_ = smoothstep(0.60, 0.66, noise2(vec2(a, world.y) * 0.55 + 11.0));
            albedo *= (0.76 + 0.32 * dirt) * (1.0 + 0.10 * patch_); if (fine) albedo *= 1.0 + 0.16 * k * (noise2(vec2(a, world.y) * 26.0) - 0.5);
        } else if (st == 23u) { // a window: a blind or curtains behind the pane, a lamp on inside some of them after dark
            float h = hash12(vec2(float(vParams.w), 3.0)), g2 = fract(h * 13.7); vec3 cloth = mix(vec3(0.62, 0.58, 0.50), vec3(0.45, 0.50, 0.52), g2);
            float half_ = h < 0.35 ? step(vUV.y, 0.0) : h < 0.6 ? step(0.45 + 0.4 * g2, vUV.y) * (0.75 + 0.25 * step(0.35, fract(vUV.y * 14.0))) : step(0.30, abs(vUV.x - 0.5)) * (0.7 + 0.3 * sin(vUV.x * 90.0));
            albedo = mix(vec3(0.030, 0.036, 0.040), cloth * 0.55, half_ * 0.85); spec = 0.55; gloss = 120.0;
            emissive += night * step(0.48, fract(h * 7.3)) * mix(vec3(0.95, 0.62, 0.30), vec3(0.65, 0.72, 0.85), step(0.82, fract(h * 29.1))) * (0.35 + 0.55 * half_ * cloth);
        } else { // painted sheet metal: ribs, rust at the edge
            float r = vUV.x / 0.11, f = abs(fract(r) - 0.5) * 2.0; albedo *= (0.80 + 0.24 * mix(0.5, f, k)) * (0.80 + 0.28 * dirt); albedo = mix(albedo, vec3(0.24, 0.11, 0.05), 0.55 * smoothstep(0.70, 0.86, dirt)); spec = 0.18; gloss = 30.0;
        }
    } else if (mat == MAT_EMISSIVE && vParams.y == 40u) { // a screen in a car
        vec2 a = dFdx(vUV) * 0.25, b = dFdy(vUV) * 0.25; vec3 c = (texture(screenMap, vUV + a + b).rgb + texture(screenMap, vUV + a - b).rgb + texture(screenMap, vUV - a + b).rgb + texture(screenMap, vUV - a - b).rgb) * 0.25;
        emissive += pow(c, vec3(2.2)) * mix(2.3, 0.62, night); albedo = vec3(0.012); spec = 0.03; gloss = 140.0;
    } else if (mat == MAT_EMISSIVE) {
        // vParams.y: 1 = always on, 2 = only at night, 3 = brake/tail (instance driven)
        float on = vParams.y == 2u ? night : 1.0;
        emissive += albedo * on * (vParams.y == 2u ? 6.0 : 2.5) * (vParams.y == 3u ? vInst.x * mix(1.5, 2.2, night) : 1.0);
        if (vParams.y == 4u) emissive = albedo * vInst.z * 6.0; // headlights
        if (vParams.y >= 5u) { // reversing lamp, then indicators (vInst.w: 1 reverse, 2 left, 4 right)
            uint bits = uint(vInst.w + 0.5);
            uint need = vParams.y == 5u ? 1u : (vLocal.x > 0.0 ? 2u : 4u);
            emissive = albedo * ((bits & need) != 0u ? 4.0 : 0.0);
        }
        if (vParams.y >= 3u) { spec = vParams.y == 4u || vParams.y == 5u ? 0.5 : 0.12; gloss = 90.0; } // coloured lenses keep their colour in the sun
    } else if (mat == MAT_NEON) {
        float flick = 0.85 + 0.15 * sin(g.camPos.w * 2.0 + float(vParams.w));
        emissive += albedo * (0.4 + night * 2.2) * flick;
    } else if (mat == MAT_FOLIAGE) {
        if (vParams.z == 0u) { // clipped hedges: leaves in the shader
            vec2 lp = abs(n.y) > 0.6 ? world.xz : vec2(world.x + world.z, world.y);
            albedo *= 0.35 + 1.1 * (noise2(lp * 9.0) * 0.5 + noise2(lp * 23.0) * 0.5);
        }
        if (vParams.z == 2u) { // the same dry patches as the ground it stands on
            float dry = smoothstep(0.36, 0.70, noise2(world.xz * 0.075 + 20.0) * 0.6 + noise2(world.xz * 0.31) * 0.4);
            albedo = mix(albedo, vec3(0.36, 0.285, 0.13) * (0.6 + vUV.y * 0.6), dry * 0.75);
        }
        spec = 0.04; gloss = 14.0;
    } else if (mat == MAT_ROOF) {
        if (n.y < 0.97 && albedo.r > albedo.b * 1.8) { // clay tiles in rows down the slope
            vec2 dn = normalize(n.xz + vec2(1e-5)); float down = dot(world.xz, dn) / max(n.y, 0.3), side = dot(world.xz, vec2(-dn.y, dn.x));
            float row = down / 0.36, k = 1.0 - smoothstep(25.0, 90.0, camDist);
            float curve = abs(fract(side / 0.24 + 0.5 * step(0.5, fract(floor(row) * 0.5))) - 0.5) * 2.0;
            albedo *= 0.82 + 0.30 * hash12(vec2(floor(side / 0.24), floor(row))) * k;
            albedo *= mix(1.0, (0.62 + 0.42 * (1.0 - curve * curve)) * (0.72 + 0.28 * smoothstep(0.0, 0.25, fract(row))), k);
        } else {
            albedo *= 0.62 + 0.22 * noise2(world.xz * 0.35) + 0.16 * noise2(world.xz * 2.3); // tar, gravel and stains
            if (n.y < 0.97) { // shingles in rows down the slope
                vec2 dn = normalize(n.xz + vec2(1e-5)); float down = dot(world.xz, dn) / 0.17, side = dot(world.xz, vec2(-dn.y, dn.x)) / 0.30, k = 1.0 - smoothstep(15.0, 55.0, camDist);
                albedo *= mix(1.0, (0.82 + 0.34 * hash12(vec2(floor(side + 0.5 * floor(down)), floor(down)))) * (0.80 + 0.20 * smoothstep(0.0, 0.3, fract(down))), k);
            } else albedo *= 1.0 - 0.22 * step(0.985, max(fract(world.x / 4.0), fract(world.z / 9.0)));
        }
    }
#endif
    emissive += albedo * vInst.x * (mat == MAT_EMISSIVE ? 0.0 : 1.0);

    float pud = 0.0;
    // Wet surfaces: darker, glossier; puddles on roads and pavements reflect the sky and the lights.
    if (wet > 0.01 && mat != MAT_GLASS && mat != MAT_EMISSIVE && mat != MAT_NEON) {
        albedo *= mix(1.0, mat == MAT_PAINT || mat == 11u ? 0.85 : 0.6, wet);
        spec = max(spec, wet * up * 0.35);
        gloss = mix(gloss, 110.0, wet * up);
        if (mat == MAT_ROAD || mat == MAT_SIDEWALK || mat == MAT_ROOF) {
            float pn = noise2(world.xz * 0.21) * 0.65 + noise2(world.xz * 0.93 + 7.0) * 0.35;
            pud = smoothstep(0.58, 0.72, pn + (wet - 1.0) * 0.35) * up * smoothstep(0.3, 0.8, wet);
            albedo *= 1.0 - pud * mix(0.6, 0.25, night); // after dark a black pool reads as a shadow of nothing
            spec = mix(spec, 0.9, pud);
            gloss = mix(gloss, 600.0, pud);
            // rain ripples
            float t = g.camPos.w;
            vec2 rp = vec2(noise2(world.xz * 6.0 + t * 3.0), noise2(world.xz * 6.0 - t * 2.7 + 11.0)) - 0.5;
            n = normalize(n + vec3(rp.x, 0.0, rp.y) * (0.06 + 0.25 * rainHere) * pud * (1.0 - smoothstep(8.0, 35.0, camDist)));
        }
    }

    // What stands still takes the shadows of people and cars; those shade themselves well enough.
#ifdef CHARACTER
    const bool still = false;
#else
    bool still = !indoor && !cabin && mat != MAT_PAINT && (uint(max(vInst.w, 0.0) + 0.5) & 1024u) == 0u;
#endif
#ifdef CHARACTER
    float contact = 1.0; // nobody stands on their own shoulders
#else
    float contact = still || (indoor && !cabin && mat != MAT_PAINT && n.y > 0.5) ? contactShade(vRel, n) : 1.0;
#endif
    ao *= contact;

    // Lighting
    vec3 L = g.sunDir.xyz;
    bool sunUp = g.sunDir.w > 0.0; // after dark none of this is worked out
    float ndl = sunUp ? max(dot(n, L), 0.0) : 0.0;
    float sh = ndl > 0.0 ? sampleShadow(vRel, n) : 0.0;
#ifdef RAYS // what the shadow map is too coarse for: the last centimetres under things, thin edges, grilles
    if (sh > 0.01 && camDist < 25.0 + 45.0 * g.probeAt.w && !indoor && !cabin) {
        float a = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy + 5.588238 * mod(g.probeShift.w, 64.0), vec2(0.06711056, 0.00583715)))), r = 0.006 * sqrt(fract(a * 7.13));
        vec3 t = normalize(cross(L, vec3(0.0, 0.0, 1.0))), d = normalize(L + (t * cos(a) + cross(L, t) * sin(a)) * r); // the sun is a disc: a soft edge once frames are laid over each other
        if (blocked(vRel + n * (0.012 + camDist * 0.0008), d, 0.01, 12.0)) sh *= smoothstep(15.0 + 35.0 * g.probeAt.w, 25.0 + 45.0 * g.probeAt.w, camDist);
    }
#endif
    if (ndl > 0.0) sh *= cloudShade(world);
    vec3 sunLight = g.sunColor.rgb * ndl * sh * g.sunDir.w;
#ifdef CHARACTER
    if (sunUp) {
        float raw = dot(n, L);
        vec3 wrap = clamp((vec3(raw) + sss) / (1.0 + sss), 0.0, 1.0);
        sunLight = g.sunColor.rgb * mix(vec3(ndl), wrap * wrap, step(0.001, sss.r)) * (raw > 0.0 ? sh : mix(1.0, sh, 0.5) * sampleShadow(vRel, vec3(0.0))) * g.sunDir.w;
        float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0);
        sunLight += g.sunColor.rgb * sheen * rim * sh * ndl * g.sunDir.w;
    }
#endif
#ifndef CHARACTER
    if (leaf && sunUp) {
        float raw = dot(n, L), s2 = raw > 0.0 ? sh : sampleShadow(vRel, vec3(0.0)) * cloudShade(world);
        float glowing = pow(max(dot(-V, L), 0.0), 3.0); // against the sun
        sunLight = g.sunColor.rgb * g.sunDir.w * s2 * (max(raw * 0.75 + 0.25, 0.0) * 0.80 + vec3(0.50, 0.62, 0.18) * glowing);
    }
#endif
    vec3 H = normalize(L + V);
    // A highlight is never finer than the surface turns from one pixel to the next: what would flicker is spread out instead
    // (Kaplanyan and others 2016, Tokuyoshi and Kaplanyan 2019).
    if (gloss > 1.0) gloss = max(2.0 / (2.0 / (gloss + 2.0) + bend) - 2.0, 1.0);
    float lobe = chrome > 0.5 ? 40.0 : max(2.0 / (2.0 / 902.0 + bend) - 2.0, 1.0);
    vec3 specular = vec3(0.0);
    if (ndl > 0.0 && spec > 0.0) specular = g.sunColor.rgb * spec * pow(max(dot(n, H), 0.0), gloss) * sh * g.sunDir.w * ndl * (gloss + 8.0) / 8.0 * 0.15;
    // Moon light
    vec3 moonL = g.moonDir.xyz;
    vec3 moonLight = vec3(0.22, 0.3, 0.5) * g.moonDir.w * max(dot(n, moonL), 0.0);
    uint lit_ = uint(g.localInfo.w + 0.5);
    // Hemisphere ambient
    vec3 amb = mix(g.ambientGround.rgb, g.ambientSky.rgb, n.y * 0.5 + 0.5) * ao;
    // walls in a shaded street still get the light thrown back by the sunny side and the pavement
    amb += g.sunColor.rgb * g.sunDir.w * max(g.sunDir.y, 0.0) * vec3(0.074, 0.066, 0.055) * (1.0 - abs(n.y)) * ao;
    vec3 skyPart = amb;
    amb += lightningLight(vRel) * (n.y * 0.4 + 0.6) * ao;
    // ceiling lamps: constant after tone mapping (divide out the sky-driven auto exposure) so a shop looks the same day or night
    if (indoor) amb = amb * 0.15 + vec3(1.0, 0.94, 0.84) * (0.78 + 0.18 * max(-n.y, 0.0) + 0.12 * n.y) * ao * 0.4 / max(g.ambientSky.w, 0.2);
    bool room = g.interiorMax.w > 0.5 && inInterior(vRel); // the workshop, when it is the room the player is in: brighter under its strip lights, darker in the corners
    vec3 lampsHere = vec3(0.0);
    if (room) {
        vec2 c = vRel.xz - (g.interiorMin.xz + g.interiorMax.xz) * 0.5;
        amb *= 0.70 + 0.48 * exp(-dot(c, c) * 0.022);
        vec3 r = reflect(-V, n); // and the strips again in anything polished
        if (r.y > 0.05) {
            vec2 h = c + r.xz * ((g.interiorMax.y - 0.5 - vRel.y) / r.y);
            float soft = mat == MAT_PAINT ? 0.06 : 0.45;
            lampsHere = vec3(1.0, 0.98, 0.94) * smoothstep(0.14 + soft, 0.14 - soft * 0.5, abs(abs(h.x) - 2.2)) * smoothstep(4.4 + soft, 4.4 - soft, abs(h.y - 0.4)) * 2.6 / max(g.ambientSky.w, 0.2);
        }
    }
    // The road under the bay goes from daylight to lamplight by degrees: bright lamps and what the mouth lets in, then less, then pools under single lamps.
    float deep = tube - g.tunnelInfo.y, dayIn = 0.0; bool bore = deep > 0.0;
    if (bore) {
        dayIn = exp(-deep / 17.0) * (1.0 - night);
        float full = 1.0 - smoothstep(35.0, 95.0, deep);
        amb *= mix(0.72 + 0.20 * cos(deep * 0.6283 - 3.1416), 0.84 + 0.46 * (1.0 - night), full);
        amb = mix(amb, amb * vec3(1.04, 0.98, 0.86), 1.0 - full);
        amb *= mix(0.72, 1.0, smoothstep(0.0, 14.0, deep));
        amb += (g.ambientSky.rgb * 0.55 + g.ambientGround.rgb * 0.45) * dayIn * ao;
    } else if (deep > -16.0 && tube >= 0.0 && world.y < -1.0) amb += vec3(1.0, 0.95, 0.86) * 0.16 / max(g.ambientSky.w, 0.2) * exp(deep / 7.0) * ao; // the first lamps spill out over the ramp
    if (cabin) amb = mix(amb, (g.ambientSky.rgb * 0.6 + g.ambientGround.rgb * 0.4) * ao, 0.45) * 1.7 + g.sunColor.rgb * g.sunDir.w * max(L.y, 0.0) * 0.05 * ao + vec3(0.046, 0.045, 0.048) * night; // daylight bounces around in there; the dials' glow at night
    if (cabin) amb = mix(amb, vec3(dot(amb, vec3(0.30, 0.59, 0.11))), 0.45); // and loses the blue of the sky on the way
    // Sky reflection for glossy surfaces
    vec3 R = reflect(-V, n);
    float fres = pow(1.0 - max(dot(n, V), 0.0), 5.0);
    // Water on the ground mirrors a fiftieth of what is overhead when looked down on, and most of it only near the horizon;
    // where the road is merely damp the stones break that up.
    bool ground_ = mat == MAT_ROAD || mat == MAT_SIDEWALK || mat == MAT_ROOF || mat == MAT_TERRAIN;
    float shine = ground_ && !room ? wet > 0.0 ? spec * (0.03 + mix(0.22, 0.62, pud) * fres) : spec * 0.25 * (0.2 + fres) : spec * (0.6 + fres);
#ifdef CHARACTER
    vec3 refl = skyColor(R, false) * spec * (fres * 0.35 + 0.02) * ao; // skin and cloth aren't mirrors
#else
    vec3 refl = spec > 0.0 && (mat != MAT_PAINT || cabin) ? (fine && spec > 0.15 ? skyWithClouds(R) : fine || spec > 0.15 ? skyColor(R, false) : mix(g.fogColor.rgb, g.skyZenith.rgb, clamp(R.y * 1.6, 0.0, 1.0))) * shine : vec3(0.0); // tar and plaster on a phone: two colours of sky are plenty
    vec3 boreEnv = vec3(0.0); // what is mirrored under the bay: the sooty crown, its two rows of lamps, and daylight near the mouths
    if (bore) {
        vec2 td = (g.tunnel.zw - g.tunnel.xy) / g.tunnelInfo.z, r2 = vRel.xz - g.tunnel.xy, ts = vec2(-td.y, td.x);
        float road = max(-5.6 - deep * 0.075, -12.5), up_ = max(R.y, 0.02), l = dot(r2, ts) + dot(R.xz, ts) * max(road + 5.3 - world.y, 0.1) / up_;
        float soft = mat == MAT_PAINT ? 0.10 : 0.9, warm = 1.0 - smoothstep(35.0, 95.0, deep);
        float strip = smoothstep(0.20 + soft, 0.20, abs(abs(l) - 3.4)) * smoothstep(0.02, 0.10, R.y);
        float along = dot(r2, td) + dot(R.xz, td) * max(road + 5.3 - world.y, 0.1) / up_; along = min(along, g.tunnelInfo.z - along) - g.tunnelInfo.y;
        strip *= mix(smoothstep(3.0 + soft, 2.0 - soft * 0.5, abs(fract(along / 10.0) - 0.5) * 10.0), 1.0, warm);
        boreEnv = (vec3(0.055, 0.052, 0.047) + mix(vec3(1.0, 0.86, 0.64), vec3(1.0, 0.96, 0.88), warm) * strip * (mat == MAT_PAINT ? 1.9 : 0.8)) / max(g.ambientSky.w, 0.2) + g.fogColor.rgb * dayIn * 0.5;
        refl = boreEnv * (ground_ ? (0.010 + 0.30 * fres) * smoothstep(0.30, 0.75, noise2(world.xz * 0.35) * 0.7 + noise2(world.xz * 1.9) * 0.3) : min(spec, 0.6) * (0.10 + 0.6 * fres)); // the road is damp in patches: it always seeps a little
    }
    // Under a shop's roof everything shiny shows a pale ceiling with its lamps and the walls below that, never the sky.
    bool roofed = indoor && !room && !bore && !cabin && tube < 0.0 && !(mat == MAT_GLASS && abs(n.y) < 0.5 && !inInterior(vRel)); // all but a shop window seen from the street
    vec3 hall = vec3(0.0);
    if (roofed) {
        float tubes = smoothstep(0.55, 0.95, R.y) * smoothstep(0.34, 0.22, abs(fract((world.x + R.x * 2.0 / max(R.y, 0.2)) * 0.36) - 0.5));
        hall = (mix(vec3(0.16, 0.15, 0.13), vec3(0.40, 0.37, 0.32), smoothstep(-0.1, 0.6, R.y)) + vec3(1.0, 0.94, 0.84) * tubes * 0.5) / max(g.ambientSky.w, 0.2);
        if (mat != MAT_PAINT && spec > 0.0) refl = hall * min(spec, 0.8) * (0.10 + 0.6 * fres);
    }
    if (cabin) refl = mix(refl, vec3(dot(refl, vec3(0.30, 0.59, 0.11))), 0.55) * (indoor ? 0.45 : 1.0) * (vParams.w == 5u ? 0.5 : 0.35); // through the windows, not straight from the sky
    if (room && mat == MAT_SIDEWALK && n.y > 0.5) refl += lampsHere * (0.035 + fres * 0.5);
    bool burnt = (uint(max(vInst.w, 0.0) + 0.5) & 16u) != 0u;
    if (mat == MAT_PAINT && burnt) { refl *= 0.15; specular *= 0.1; }
    else if (mat == MAT_PAINT) {
        // clear coat: a sharp, thin mirror over the colour. Below the horizon it shows the street, not the sky.
        float coat = chrome > 0.5 ? 0.16 + 0.34 * fres : 0.045 + 0.75 * fres;
        vec3 ground = (g.ambientGround.rgb * 0.8 + g.sunColor.rgb * g.sunDir.w * max(g.sunDir.y, 0.0) * 0.16) * vec3(0.75, 0.74, 0.72);
        float line = smoothstep(-0.04, 0.10, R.y);
        // a darker band where buildings and trees stand against the sky
        vec3 env = mix(ground, skyWithClouds(vec3(R.x, max(R.y, 0.03), R.z)) * mix(0.55, 1.0, smoothstep(0.05, 0.45, R.y)), line);
        if (chrome > 0.5) env = mix(ground, mix(g.fogColor.rgb, g.skyZenith.rgb, clamp(R.y * 1.3, 0.0, 1.0)) * 0.85, smoothstep(-0.45, 0.55, R.y));
        if (room) env = mix(vec3(0.05), vec3(0.30, 0.28, 0.25), smoothstep(-0.2, 0.4, R.y)) / max(g.ambientSky.w, 0.2) + lampsHere * 1.6;
        if (roofed) env = hall;
        if (bore) env = mix(vec3(0.03) / max(g.ambientSky.w, 0.2), boreEnv, smoothstep(-0.05, 0.10, R.y));
        refl = env * coat * mix(0.4, 1.0, ao) * (1.0 - worn);
        if (ndl > 0.0) specular += (1.0 - worn) * g.sunColor.rgb * pow(max(dot(n, H), 0.0), lobe) * 18.0 * (lobe / 900.0) * sh * g.sunDir.w * ndl;
    }
    if (cabin && vParams.w == 8u) { // a mirror: sky, a skyline fixed to the compass, and the ground sliding past
        R = n; // the mesh says where it looks
        float az = atan(R.x, R.z) * 9.0, cell = floor(az), high = 0.03 + 0.15 * hash12(vec2(cell, 7.0)) * step(0.25, hash12(vec2(cell, 3.0)));
        vec3 day = g.ambientSky.rgb * 0.5 + g.sunColor.rgb * g.sunDir.w * max(g.sunDir.y, 0.0) * 0.20;
        refl = skyWithClouds(R);
        if (R.y < high && R.y > 0.0) {
            vec2 w = vec2(fract(az) * 7.0, R.y * 60.0); float pane = step(0.35, fract(w.x)) * step(0.45, fract(w.y));
            refl = day * mix(vec3(0.42, 0.40, 0.37), vec3(0.22, 0.24, 0.27), pane) * (0.7 + 0.5 * hash12(vec2(cell, 11.0)));
            refl += vec3(1.0, 0.72, 0.40) * night * pane * step(0.6, hash12(floor(w) + cell * 13.0)) * 0.55;
        } else if (R.y <= 0.0) {
            vec2 at = world.xz + R.xz * min(1.3 / max(-R.y, 0.004), 120.0);
            refl = mix(day * 0.30 * (0.75 + 0.5 * noise2(at * 0.45)), refl, smoothstep(-0.05, 0.0, R.y) * 0.5);
        }
        refl *= 0.85;
    }
#endif

    // Player headlights (spot light)
    vec3 head = vec3(0.0);
    if (g.headlightPos.w > 0.1) {
        vec3 toP = vRel - g.headlightPos.xyz;
        float d = length(toP);
        vec3 ld = toP / max(d, 0.001);
        float cone = smoothstep(g.headlightDir.w, g.headlightDir.w + 0.08, dot(ld, g.headlightDir.xyz));
        if (cone > 0.0) {
            if ((lit_ & 2u) != 0u) cone *= localShadow(9, vRel + n * (0.03 + 0.004 * d) - ld * 0.05, 1.0);
            head = vec3(1.0, 0.92, 0.8) * g.headlightPos.w * cone * (0.10 * max(n.y, 0.0) + max(dot(n, -ld), 0.0)) * 140.0 / (d * d + 45.0);
            if (wet > 0.01 && cone > 0.0) {
                vec3 hh = V - ld;
                float nh = clamp(dot(n, hh) * inversesqrt(max(dot(hh, hh), 1e-8)), 0.0, 1.0);
                float glare = cone * spec * pow(nh, gloss) * (gloss + 8.0) / 8.0 * 1.5 / (d * d * 0.05 + 1.0) * wet;
                if (mat == MAT_ROAD || mat == MAT_SIDEWALK) glare /= 1.0 + 0.85 * glare;
                specular += vec3(1.0, 0.92, 0.8) * glare;
            }
        }
    }
    // Helicopter searchlight: a hard-edged white pool that follows the player
    if (g.spotPos.w > 0.0 && !indoor) {
        vec3 toP = vRel - g.spotPos.xyz;
        float d = length(toP);
        vec3 ld = toP / max(d, 0.001);
        float cone = smoothstep(g.spotDir.w, g.spotDir.w + 0.006, dot(ld, g.spotDir.xyz));
        if ((lit_ & 4u) != 0u && cone > 0.0) cone *= localShadow(10, vRel + n * 0.08 - ld * 0.05, 1.0);
        head += vec3(0.92, 0.96, 1.0) * cone * max(dot(n, -ld), 0.0) * g.spotPos.w / (d * d * 0.02 + 1.0);
    }
    // Everyone else's headlights, and the red of their brake lamps on the road
    for (int i = 0; i < int(g.localInfo.z); i++) {
        vec3 r = vRel - g.carPos[i].xyz; float d2 = dot(r, r);
        if (d2 > 1600.0) continue;
        vec3 f = g.carDir[i].xyz;
        vec3 a = r - f;
        float forwardDot = dot(a, f);
        // Reject pixels outside the beam before normalizing either vector.
        float a2 = dot(a, a), f2 = max(dot(f, f), 1e-8);
        if (forwardDot > 0.0 && forwardDot * forwardDot > 0.81 * a2 * f2) {
            float al = sqrt(a2);
            vec3 ad = a / max(al, 0.01);
            float cone = smoothstep(0.90, 0.985, dot(ad, f) * inversesqrt(f2)) * (1.0 - smoothstep(24.0, 40.0, al));
            head += vec3(1.0, 0.93, 0.82) * g.carPos[i].w * cone * (0.10 * max(n.y, 0.0) + max(dot(n, -ad), 0.0)) * 120.0 / (a2 + 45.0);
        }
        vec3 b = r + f; float bl2 = dot(b, b);
        if (bl2 < 49.0 && g.carDir[i].w > 0.0)
            head += vec3(1.0, 0.07, 0.04) * g.carDir[i].w * smoothstep(-0.2, 1.0, -dot(b, f) * inversesqrt(f2)) * (0.35 + 0.65 * max(dot(n, -b) / sqrt(bl2 + 0.01), 0.0)) * (1.0 - smoothstep(9.0, 49.0, bl2)) / (bl2 + 1.5);
    }
    // City light after dark.
    vec3 street = vec3(0.0); float kept = 1.0;
    if (night > 0.0 && !indoor) street = nightLight(world, n, still, kept) * contact * night * (mat == MAT_ROAD ? 1.0 - 0.35 * wet : cabin ? 0.22 : 1.0); // a wet road turns it into reflections
    if (wet > 0.05 && night > 0.0 && (mat == MAT_ROAD || mat == MAT_SIDEWALK)) {
        // the lamps mirrored in it, stretched toward the viewer
        float glossW = max(gloss, 250.0);
        for (int i = 0; i < int(g.shadeInfo.w); i++) {
            vec3 toL = g.glintPos[i].xyz - vRel;
            float dist2 = dot(toL, toL);
            vec3 h = toL * inversesqrt(dist2) + V;
            float nh = min(dot(n, h) * inversesqrt(dot(h, h)), 1.0);
            if (nh < 0.95) continue; // 0.95^250 is below 0.000003
            float hl = pow(nh, glossW) * (glossW + 8.0) / 8.0;
            float glare = night * hl * spec * 9.0 / (dist2 + 20.0) * wet;
            specular += g.glintCol[i].rgb * glare / (1.0 + 1.35 * glare);
        }
    }
    if (pud > 0.0 && night > 0.0 && !indoor) { // a puddle shows the lit street beyond it
        vec4 t = textureLod(nightMap, (world.xz + R.xz / max(R.y, 0.12) * 1.6 - g.worldInfo.x) / g.worldInfo.y, 0.0);
        refl += t.rgb * t.rgb * 3.0 * night * pud * (0.05 + 0.40 * fres);
    }
    amb *= mix(1.0, kept, 0.6 * night); // the glow of the sky comes partly from the same lamps; without this a shadow's depth depends on what else is lit
    // Moonlight is for where the lamps don't reach: under them its shadows would only confuse.
    float moonK = 1.0 - smoothstep(0.01, 0.09, max(street.r, street.b) / max(kept, 0.2));
    moonLight *= moonK;
    if ((lit_ & 1u) != 0u && !indoor && moonK > 0.0 && dot(n, moonL) > 0.0) moonLight *= sampleShadow(vRel, n, !fine);

    if (mat == MAT_SIGN && vParams.y >= 8u) { // a lens: lit or not (vInst.w: 32 red, 64 amber, 128 green, 256 walk, 512 hand)
        bool lit = (uint(vInst.w + 0.5) & (32u << (vParams.y - 8u))) != 0u;
        vec3 lens = albedo; albedo *= 0.07;
        emissive += lens * (lit ? mix(2.6, 3.4, night) : 0.0);
    } else if (mat == MAT_SIGN) { emissive += albedo * head * 1.6; if (vParams.y == 1u) emissive += albedo * night * 0.34; } // the coating sends headlights back
    if (!indoor && (mat == MAT_ROAD || mat == MAT_SIDEWALK))
        amb *= 1.0 - 0.18 * night * (1.0 - smoothstep(0.0, 0.38, street.r));
#ifdef RICH
    // How strong a mirror this is, by the same figures as above. Kept apart, so that a real reflection can take the place of the painted one.
#ifdef CHARACTER
    float mirror = 0.0; const bool moves = true;
#else
    float mirror = cabin || leaf || indoor && !bore ? 0.0 : mat == MAT_PAINT ? (burnt ? 0.0 : (chrome > 0.5 ? 0.16 + 0.34 * fres : 0.045 + 0.75 * fres) * mix(0.4, 1.0, ao) * (1.0 - worn)) : spec > 0.03 && gloss > 30.0 ? shine : 0.0;
    const bool moves = !still && !indoor && !cabin;
#endif
    if (g.jitter.z < 0.5) mirror = 0.0;
    float haze = mirror > 0.0 ? fogKeep(vRel) : 0.0;
    outMirror = mirror > 0.0 ? vec4(min(refl, vec3(60.0)) * haze, mirror * haze) : vec4(0.0);
    if (mirror > 0.0) refl = vec3(0.0);
    outMotion = motionOf(vBefore);
    outSurface = vec4(packDir(n), clamp(mat == MAT_PAINT ? chrome > 0.5 ? 0.32 : sqrt(0.0004 + bend) : !ground_ && gloss > 55.0 ? 0.03 : sqrt(2.0 / (gloss + 2.0)), 0.0, 1.0), moves ? KIND_MOVES : KIND_STILL);
#endif
#ifdef RICH
    outBase = vec4(0.0);
    if (g.voxelAt.w > 0.0 && !indoor && !cabin && !bore && tube < 0.0) { // its share of sky and bounced light comes later (rich_bounce.frag)
        float lamps = mix(1.0, kept, 0.6 * night) * (mat == MAT_ROAD || mat == MAT_SIDEWALK ? 1.0 - 0.18 * night * (1.0 - smoothstep(0.0, 0.38, street.r)) : 1.0);
        amb = max(amb - skyPart * lamps, vec3(0.0)); outBase = vec4(sqrt(clamp(albedo * ao * lamps, 0.0, 1.0)), 1.0);
    }
#endif
    vec3 col = albedo * (sunLight + moonLight + amb + head + street + pointLightAt(vRel, n)) + specular + refl + emissive;
    if (g.weatherInfo2.z > 0.5) { outColor = vec4(vec3(kept * contact) * 0.12, 1.0); return; }
    col = applyFog(col, vRel, -V);
#ifndef CHARACTER
    if (bore && !cabin) { // fumes: the far end is seen through them, lit by the lamps and, near a mouth, by the day
        float len = length(vRel), f = 1.0 - exp(-max(len - 6.0, 0.0) * 0.0042);
        col = mix(col, vec3(0.115, 0.104, 0.086) / max(g.ambientSky.w, 0.2) + g.fogColor.rgb * dayIn * 0.45, f);
    }
#endif
    outColor = vec4(col, 1.0);
}
