// Painted detail for people, looked up from the position on the unposed body (metres).
float h13(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
float n3(vec3 p) {
    vec3 i = floor(p), f = fract(p), u = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(h13(i), h13(i + vec3(1, 0, 0)), u.x), mix(h13(i + vec3(0, 1, 0)), h13(i + vec3(1, 1, 0)), u.x), u.y),
               mix(mix(h13(i + vec3(0, 0, 1)), h13(i + vec3(1, 0, 1)), u.x), mix(h13(i + vec3(0, 1, 1)), h13(i + vec3(1, 1, 1)), u.x), u.y), u.z);
}
// Bend the normal by a height in metres, using screen derivatives.
vec3 bumpN(vec3 n, float h) {
    vec3 dx = dFdx(vRel), dy = dFdy(vRel);
    vec3 r1 = cross(dy, n), r2 = cross(n, dx);
    float det = dot(dx, r1);
    vec3 gr = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
    return normalize(max(abs(det), 1e-12) * n - gr);
}
float band(float x, float c, float w, float aa) { return 1.0 - smoothstep(w - aa, w + aa, abs(x - c)); }

void face(inout vec3 albedo, inout vec3 n, inout float spec, inout float gloss, inout vec3 sss, float aa) {
    vec3 p = vLocal;
    float ax = abs(p.x), sx = sign(p.x);
    vec3 hair = vSecond.rgb;
    float fem = vInst.z, front = smoothstep(0.02, 0.05, p.z);
    // warmer cheeks, nose and ears, cooler jaw
    float blush = exp(-dot(vec2(ax - 0.040, p.y - 1.635) / 0.018, vec2(ax - 0.040, p.y - 1.635) / 0.018)) * front;
    blush += exp(-dot(vec2(ax, p.y - 1.636) / 0.012, vec2(ax, p.y - 1.636) / 0.012)) * front * 0.8 + smoothstep(0.070, 0.080, ax) * 0.6;
    albedo = mix(albedo, albedo * vec3(1.12, 0.80, 0.76), clamp(blush, 0.0, 1.0) * (0.45 + 0.25 * fem));
    // lips
    float lipTop = 1.6098 - 0.0022 * exp(-ax * ax / 0.000012) - ax * ax * 9.0, lipBot = 1.5905 + ax * ax * 14.0;
    float lips = smoothstep(lipBot - aa, lipBot + aa + 0.0008, p.y) * (1.0 - smoothstep(lipTop - aa - 0.0008, lipTop + aa, p.y)) * (1.0 - smoothstep(0.0225, 0.0255, ax)) * front;
    vec3 lipC = albedo * mix(vec3(0.90, 0.58, 0.55), vec3(0.95, 0.38, 0.40), fem);
    albedo = mix(albedo, lipC, lips * 0.85);
    albedo *= 1.0 - 0.55 * band(p.y, 1.6022 - ax * ax * 1.5, 0.0008, aa) * (1.0 - smoothstep(0.020, 0.026, ax)) * front;
    spec = mix(spec, 0.22 + 0.12 * fem, lips); gloss = mix(gloss, 40.0, lips);
    // brows
    vec2 bp = vec2(ax, p.y);
    float bx = (ax - 0.012) / 0.040;
    float by = 1.6895 + 0.0070 * sin(clamp(bx, 0.0, 1.0) * 2.3) - 0.002;
    float bw = mix(0.0042, 0.0014, clamp(bx, 0.0, 1.0)) * mix(1.0, 0.70, fem);
    float brow = band(p.y, by, bw, aa + 0.0010) * smoothstep(-0.04, 0.08, bx) * (1.0 - smoothstep(0.90, 1.05, bx)) * front;
    brow *= 0.75 + 0.35 * n3(vec3(p.x * 900.0, p.y * 350.0, 1.0));
    albedo = mix(albedo, hair * 0.55 + vec3(0.004), clamp(brow, 0.0, 1.0) * 0.9);
    // stubble to full beard
    float bd = vSecond.w;
    if (bd > 0.0) {
        float line = smoothstep(1.640, 1.618, p.y - ax * 0.35 + 0.012) * smoothstep(1.525, 1.550, p.y);
        float tash = band(p.y, 1.6165, 0.0055, 0.002) * (1.0 - smoothstep(0.022, 0.030, ax));
        float side = smoothstep(0.050, 0.060, ax) * smoothstep(1.665, 1.640, p.y) * smoothstep(-0.012, 0.004, p.z);
        float m = max(max(line * smoothstep(-0.01, 0.015, p.z), tash * front), side) * (1.0 - lips);
        m *= 0.55 + 0.65 * n3(p * 1500.0) * smoothstep(0.0012, 0.0004, aa) + 0.25 * smoothstep(0.0004, 0.0012, aa);
        albedo = mix(albedo, hair * 0.7, clamp(m * bd, 0.0, 0.95));
    }
    // shaved / parted scalp shows the hair colour under the hair mesh
    if (vLook.z > 0.5) {
        float zf = p.y > 1.738 ? 0.2 : mix(0.004, 0.066, smoothstep(1.655, 1.735, p.y));
        float sc = smoothstep(0.006, -0.006, p.z - zf) * smoothstep(1.600, 1.625, p.y) * (1.0 - smoothstep(0.076, 0.079, ax));
        albedo = mix(albedo, hair * 0.8, sc * 0.8);
    }
    // eyes: white, iris, pupil, lash line, lids that close
    vec2 e = vec2(ax - 0.0322, p.y - 1.6672) * vec2(1.0, 1.0);
    float ex = e.x / 0.0150;
    float open = 1.0 - vInst.y;
    float up = 0.0056 * (1.0 - ex * ex * 0.95) * (1.0 + 0.10 * fem) * open - 0.0028 * vInst.y + 0.0007 * ex;
    float dn = -0.0040 * (1.0 - ex * ex) - 0.0002 + 0.0007 * ex;
    float inEye = smoothstep(-aa, aa, up - e.y) * smoothstep(-aa, aa, e.y - dn) * step(abs(ex), 1.0) * step(0.05, p.z);
    float gaze = clamp(vLook.w, -0.6, 0.6) * 0.004;
    float r = length(e - vec2(gaze * sx, 0.0002));
    vec3 ec = vec3(0.42, 0.40, 0.38) * (1.0 - 0.45 * smoothstep(0.55, 1.0, abs(ex)));
    vec3 iris = vEyes * (1.2 + 1.4 * smoothstep(0.0020, 0.0052, r)) * (0.75 + 0.5 * h13(vec3(floor(atan(e.y, e.x - gaze * sx) * 14.0), 3.0, 1.0)));
    ec = mix(ec, iris, 1.0 - smoothstep(0.0058 - aa, 0.0058 + aa, r));
    ec *= 0.25 + 0.75 * smoothstep(0.0062, 0.0050, r) + 0.75 * smoothstep(0.0052, 0.0064, r);
    ec = mix(ec, vec3(0.004), 1.0 - smoothstep(0.0025 - aa, 0.0025 + aa, r));
    ec *= mix(0.35, 1.0, smoothstep(0.0, 0.0030, up - e.y)); // shadow of the lid
    float inZone = step(abs(ex), 1.18) * step(0.05, p.z);
    float lash = band(e.y, up, 0.0009 + 0.0006 * fem, aa) * inZone * (1.0 - smoothstep(0.95, 1.15, abs(ex)));
    float lower = band(e.y, dn, 0.0004, aa) * inZone * 0.4 * (1.0 - smoothstep(0.8, 1.0, abs(ex)));
    float crease = band(e.y, up + 0.0036, 0.0006, aa + 0.0006) * inZone * 0.35 * (1.0 - smoothstep(0.7, 1.1, abs(ex)));
    albedo *= 1.0 - crease;
    albedo = mix(albedo, ec, inEye);
    albedo = mix(albedo, vec3(0.010, 0.007, 0.006), clamp(max(lash * 0.95, lower), 0.0, 1.0));
    spec = mix(spec, 0.8, inEye); gloss = mix(gloss, 300.0, inEye);
    sss *= 1.0 - inEye;
}

const uint TOP_TEE = 0u, TOP_SHIRT = 1u, TOP_HOODIE = 2u, TOP_TANK = 3u, TOP_JACKET = 4u, TOP_POLO = 5u, TOP_FLORAL = 6u, TOP_STRIPED = 7u,
           TOP_UNIFORM = 8u, TOP_TACTICAL = 9u, TOP_SUIT = 10u, TOP_SCRUBS = 11u;

void topPaint(uint top, inout vec3 albedo, inout float h, float aa, float fade) {
    vec3 p = vLocal;
    float ax = abs(p.x), front = step(0.0, p.z), body = 1.0 - smoothstep(0.17, 0.19, ax);
    vec3 two = vSecond.rgb;
    bool placket = top == TOP_SHIRT || top == TOP_FLORAL || top == TOP_UNIFORM || top == TOP_TACTICAL;
    if (top == TOP_FLORAL) { // big soft leaves and blossoms
        vec3 q = vec3(p.x, p.y, p.z * 0.6) * 11.0;
        vec2 c = q.xy + q.z * vec2(0.7, 0.3), id = floor(c), f = fract(c) - 0.5;
        float rnd = hash12(id + step(0.0, p.z) * 17.0);
        float a = atan(f.y + (rnd - 0.5) * 0.3, f.x), l = length(f + vec2(0.0, (rnd - 0.5) * 0.3));
        float petal = 1.0 - smoothstep(-0.02, 0.02, l - (0.20 + 0.13 * cos(a * 5.0 + rnd * 6.0)));
        float leaf = 1.0 - smoothstep(-0.02, 0.02, abs(sin(c.x * 2.3 + c.y * 3.7 + sin(c.y * 2.0))) - 0.22);
        albedo = mix(albedo, albedo * 0.45 + two * 0.12, leaf);
        albedo = mix(albedo, two, petal);
        albedo = mix(albedo, vec3(0.75, 0.45, 0.05), 1.0 - smoothstep(0.05, 0.08, l));
    } else if (top == TOP_STRIPED) {
        float s = abs(fract(p.y / 0.052) - 0.5) - 0.25;
        albedo = mix(albedo, two, smoothstep(-0.02, 0.02, s) );
    } else if (top == TOP_TEE) {
        float rr = fract(vInst.w * 5.31); // some have a print
        if (rr > 0.45 && p.z > 0.0) {
            vec2 c = vec2(p.x, p.y - 1.29);
            float d = rr > 0.72 ? length(c) - 0.055 : max(abs(c.x) - 0.085, abs(c.y) - 0.022);
            float pr = 1.0 - smoothstep(-aa, aa, d);
            if (rr > 0.72) pr *= step(0.35, fract((c.y + 0.06) * 34.0 * (c.y < 0.0 ? 1.0 : 0.0) + (c.y < 0.0 ? 0.0 : 0.9)));
            albedo = mix(albedo, two, pr * 0.9);
        }
        h -= 0.0012 * band(p.y, 0.922, 0.0012, aa + 0.0005) * fade;
    } else if (top == TOP_JACKET || top == TOP_SUIT) {
        float open = top == TOP_SUIT ? 0.012 + max(p.y - 1.14, 0.0) * 0.30 : 0.030 + max(p.y - 1.05, 0.0) * 0.10;
        float in_ = (1.0 - smoothstep(open - aa, open + aa, ax)) * front * step(0.86, p.y) * (top == TOP_SUIT ? step(1.14, p.y) : 1.0);
        albedo = mix(albedo, two, in_);
        if (top == TOP_SUIT && in_ > 0.0) albedo = mix(albedo, vColor.rgb * 0.5 + vec3(0.12, 0.005, 0.01), (1.0 - smoothstep(0.010 + (1.42 - p.y) * 0.05 - aa, 0.010 + (1.42 - p.y) * 0.05 + aa, ax)) * step(1.15, p.y));
        float lap = band(ax, open + 0.016, 0.016, aa) * front * step(1.13, p.y);
        albedo *= 1.0 - 0.18 * lap * float(top == TOP_SUIT);
        h += 0.0022 * lap - 0.004 * in_;
        h -= 0.002 * band(p.y, 1.02, 0.0015, aa) * step(0.07, ax) * step(ax, 0.135) * front * fade;
    } else if (top == TOP_HOODIE) {
        float pk = max(abs(ax) - 0.105 + max(p.y - 1.00, 0.0) * 0.5, abs(p.y - 1.01) - 0.060);
        h += 0.0026 * (1.0 - smoothstep(-0.002, 0.002, pk)) * front;
        float cord = band(ax, 0.030 + (1.44 - p.y) * 0.10, 0.0024, aa) * front * step(1.33, p.y) * step(p.y, 1.46);
        albedo = mix(albedo, vec3(0.6), cord * 0.8); h += 0.002 * cord;
        h += 0.0008 * sin(p.x * 900.0) * step(p.y, 0.948) * fade;
    }
    if (placket || top == TOP_POLO) {
        float y0 = top == TOP_POLO ? 1.36 : 0.90;
        float pl = band(p.x, 0.0, 0.013, aa) * front * step(y0, p.y);
        h += 0.0014 * pl;
        float by = abs(fract((p.y - 0.02) / 0.078) - 0.5) * 0.078;
        float bt = (1.0 - smoothstep(0.0042 - aa, 0.0042 + aa, length(vec2(p.x, by)))) * front * step(y0, p.y);
        albedo = mix(albedo, mix(vec3(0.75), albedo * 0.4, float(top >= 8u)), bt); h += 0.0015 * bt;
    }
    if (top == TOP_UNIFORM || top == TOP_TACTICAL) {
        float pk = max(abs(ax - 0.080) - 0.038, abs(p.y - 1.320) - 0.045);
        h += 0.0020 * (1.0 - smoothstep(-0.0015, 0.0015, pk)) * front;
        albedo *= 1.0 - 0.35 * band(p.y, 1.350, 0.0010, aa) * step(pk, 0.0) * front;
        if (top == TOP_UNIFORM) {
            vec2 c = vec2(p.x - 0.080, p.y - 1.375); // badge, over the heart
            float bd = length(c * vec2(1.15, 1.0)) - 0.019 - 0.003 * cos(atan(c.y, c.x) * 5.0);
            albedo = mix(albedo, vec3(0.75, 0.52, 0.14), (1.0 - smoothstep(-aa, aa, bd)) * front);
            float nm = max(abs(p.x + 0.080) - 0.026, abs(p.y - 1.376) - 0.006);
            albedo = mix(albedo, vec3(0.75, 0.52, 0.14), (1.0 - smoothstep(-aa, aa, nm)) * front);
            vec2 a = vec2(p.y - 1.375 + (ax - 0.235), p.z); // shoulder patch
            albedo = mix(albedo, vec3(0.55, 0.42, 0.10), (1.0 - smoothstep(0.030 - aa, 0.030 + aa, length(a))) * step(0.215, ax) * 0.8);
        }
    }
    if (top == TOP_SCRUBS) {
        float v = band(ax, (p.y - 1.36) * 0.62, 0.006, aa) * front * step(1.36, p.y);
        albedo *= 1.0 - 0.25 * v;
        float pk = max(abs(p.x - 0.075) - 0.042, abs(p.y - 1.30) - 0.048);
        h += 0.0018 * (1.0 - smoothstep(-0.0015, 0.0015, pk)) * front;
    }
}

void shadeCharacter(uint mat, float camDist, inout vec3 albedo, inout vec3 n, inout float spec, inout float gloss, inout float ao, inout vec3 sss, inout float sheen) {
    vec3 p = vLocal;
    uint style = vParams.z;
    float aa = max(length(fwidth(p)) * 0.6, 0.0001);          // metres per pixel on the body
    float fade = clamp(1.5 - aa / 0.0020, 0.0, 1.0);          // fine detail goes before it can shimmer
    float h = 0.0;
    if (mat == 11u) {
        spec = 0.16; gloss = 18.0;
        sss = vec3(0.30, 0.17, 0.12);
        albedo *= 0.93 + 0.14 * n3(p * 45.0);
        if (style > 0u) face(albedo, n, spec, gloss, sss, aa);
        else {
            // knuckles and nails
            float hand = smoothstep(1.02, 0.98, p.y) * step(0.45, abs(p.x));
            albedo = mix(albedo, albedo * vec3(1.05, 0.86, 0.82), hand * 0.5);
        }
        h = (n3(p * 1400.0) * 0.00006 + n3(p * 420.0) * 0.00010) * fade;
        n = bumpN(n, h);
        ao = mix(ao, 1.0, 0.15);
    } else if (mat == 13u) {
        // strands run down and back from the crown
        vec3 q = p - vec3(0.0, 1.70, -0.01);
        float ang = atan(q.x, -q.z);
        bool curly = style == 4u || style == 5u;
        float st = curly ? n3(p * 260.0) : n3(vec3(ang * 46.0, p.y * 16.0, length(q) * 60.0)) * 0.65 + n3(vec3(ang * 130.0, p.y * 28.0, 3.0)) * 0.35;
        albedo *= 0.35 + 1.15 * st;
        h = st * (curly ? 0.0022 : 0.0016) * mix(0.4, 1.3, fade);
        n = bumpN(n, h);
        spec = curly ? 0.05 : 0.22; gloss = 20.0; sheen = 0.2;
        if (style == 1u) { spec = 0.08; albedo = mix(albedo, albedo * 0.9, 0.5); }
    } else if (mat == 12u) {
        spec = 0.03; gloss = 10.0; sheen = 0.35;
        // soft folds; cloth gathers at the waist, elbows and knees
        float w = n3(vec3(p.x * 9.0, p.y * 15.0, p.z * 9.0) + vInst.w * 11.0) - 0.5;
        float w2 = n3(vec3(p.x * 26.0 + p.y * 14.0, p.y * 30.0 - p.x * 9.0, p.z * 24.0)) - 0.5;
        h = w * 0.0100 + w2 * 0.0036;
        if (style == 0u) topPaint(uint(vLook.x + 0.5), albedo, h, aa, fade);
        else if (style == 100u) {
            uint top = uint(vLook.x + 0.5);
            h *= 0.3;
            if (top == TOP_SUIT) albedo = vSecond.rgb;
            if (top == TOP_FLORAL) albedo *= 0.9;
        } else if (style == 50u || style == 60u) {
            float bot = vLook.y; // 0 jeans, 1 slacks
            float ax = abs(p.x);
            float legC = 0.092 + (0.925 - p.y) * 0.0995; // middle of the leg
            if (bot < 0.5 || style == 60u) {
                float denim = style == 50u ? 1.0 : 0.3;
                float worn = smoothstep(0.075, 0.0, abs(ax - legC)) * step(0.0, p.z) * smoothstep(0.45, 0.62, p.y) * smoothstep(0.90, 0.78, p.y);
                albedo = mix(albedo, albedo * 1.35 + 0.012, worn * 0.55 * denim);
                albedo *= 1.0 - 0.10 * denim * (n3(vec3(p.x * 500.0, p.y * 120.0, p.z * 500.0)) - 0.5) * fade * 2.0;
                float seam = band(p.z, -0.004, 0.0016, aa) * step(legC, ax);
                h += 0.0014 * seam;
                albedo = mix(albedo, vec3(0.42, 0.20, 0.05), band(p.z, 0.004, 0.0007, aa) * step(legC, ax) * 0.55 * denim * fade);
                float pocket = band(length(vec2(ax - 0.165, p.y - 1.000)), 0.070, 0.0010, aa) * step(0.0, p.z) * step(ax, 0.160);
                albedo *= 1.0 - 0.35 * pocket; h -= 0.0012 * pocket;
                float bp = max(abs(ax - 0.072) - 0.050, abs(p.y - 0.945) - 0.052);
                albedo *= 1.0 - 0.30 * band(bp, 0.0, 0.0010, aa) * step(p.z, 0.0);
            } else {
                h += 0.0030 * band(ax, legC, 0.0012, aa + 0.0012) * smoothstep(0.95, 0.80, p.y); // pressed crease
            }
            float fly = band(p.x, 0.012, 0.0008, aa) * step(0.0, p.z) * step(0.90, p.y);
            albedo *= 1.0 - 0.3 * fly;
        } else if (style == 80u) {
            // sneaker: pale sole, laces, stripe
            float sole = 1.0 - smoothstep(0.0255 - aa, 0.0255 + aa, p.y);
            float fx = abs(p.x) - 0.176; // about the middle of the shoe
            float lace = band(fract(p.z * 62.0), 0.5, 0.18, 0.05) * band(fx, 0.0, 0.017, aa) * step(0.045, p.z) * step(p.z, 0.115) * step(0.05, p.y);
            float str = band(p.z - 0.045 + (p.y - 0.05) * 0.8, 0.0, 0.011, aa) * step(0.022, abs(fx)) * step(p.y, 0.072);
            vec3 sc = dot(albedo, vec3(0.33)) > 0.45 ? vec3(0.12, 0.14, 0.20) : vec3(0.72);
            albedo = mix(albedo, sc, str);
            albedo = mix(albedo, vec3(0.78), lace);
            albedo = mix(albedo, vec3(0.70, 0.69, 0.66) * (0.85 + 0.15 * step(0.5, fract(p.z * 110.0))), sole);
            h = 0.0016 * lace + 0.0010 * str; spec = 0.12; gloss = 24.0; sheen = 0.0;
        } else if (style == 111u) {
            float a = atan(p.x, p.z + 0.008);
            h *= 0.15; h -= 0.0010 * band(abs(fract(a / 1.0472 + 0.5) - 0.5), 0.0, 0.010, 0.006) * step(1.735, p.y);
            vec2 c = vec2(p.x, p.y - 1.765);
            if (p.z > 0.05) albedo = mix(albedo, vSecond.rgb, 1.0 - smoothstep(-aa, aa, abs(length(c * vec2(0.8, 1.0)) - 0.012) - 0.0045));
        } else if (style == 112u) {
            h *= 0.1;
            if (p.y < 1.727 && p.z > 0.07) { albedo = vec3(0.010); spec = 0.7; gloss = 90.0; sheen = 0.0; }
            else if (p.y > 1.750 && p.y < 1.786 && p.z > 0.118 && abs(p.x) < 0.016) { albedo = vec3(0.75, 0.52, 0.14); spec = 0.6; gloss = 60.0; }
            else albedo *= 1.0 - 0.55 * step(p.y, 1.757);
        } else if (style == 114u) {
            h = 0.0016 * abs(sin(atan(p.x, p.z) * 46.0)) * mix(0.3, 1.0, fade);
        }
        float weave = (n3(p * 900.0) - 0.5) * fade;
        albedo *= 1.0 + 0.16 * weave;
        h += weave * 0.00012;
        n = bumpN(n, h);
        ao *= 0.94 + 0.12 * w;
    } else {
        // gear: leather, nylon, plastic
        spec = 0.25; gloss = 30.0;
        if (style == 120u) { spec = 1.0; gloss = 160.0; if (abs(p.x) > 0.058) { spec = 0.4; gloss = 50.0; } }
        else if (style == 121u) { if (abs(p.x) < 0.055 && abs(p.y - 1.670) < 0.018 && p.z > 0.09) { albedo = vec3(0.10, 0.045, 0.010); spec = 1.1; gloss = 140.0; } else { spec = 0.12; } }
        else if (style == 82u) { spec = 0.6; gloss = 70.0; if (p.y < 0.020) { albedo *= 0.4; spec = 0.1; } }
        else if (style == 81u) { if (p.y < 0.026) albedo *= 0.35; h = 0.0012 * band(fract(p.y * 60.0), 0.5, 0.18, 0.08) * step(0.05, p.y) * step(0.0, p.z) * fade; }
        else if (style == 90u) {
            spec = 0.06; gloss = 12.0; sheen = 0.2;
            h = 0.0014 * band(fract(p.y * 26.0), 0.5, 0.30, 0.05) + (n3(p * 700.0) - 0.5) * 0.0002 * fade;
            vec2 c = vec2(p.x, p.y - 1.31);
            if (p.z < -0.15 && abs(c.x) < 0.085 && abs(c.y) < 0.026) albedo = vec3(0.55);
        } else if (style == 91u) {
            if (p.z > 0.13 && abs(p.x) < 0.021) { albedo = vec3(0.55, 0.42, 0.16); spec = 0.8; gloss = 80.0; }
        }
        n = bumpN(n, h);
    }
}
