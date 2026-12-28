// Skinned people: SkinInstance in src/render/renderer.h.
struct Skin { vec4 bones[96]; vec4 palette[8]; vec4 params[10]; };
layout(set = 0, binding = 6, std430) readonly buffer Skins { Skin skins[]; };

void skinMatrix(uint id, uvec4 j, vec4 w, out vec4 r0, out vec4 r1, out vec4 r2) {
    w /= max(w.x + w.y + w.z + w.w, 1e-4);
    r0 = r1 = r2 = vec4(0.0);
    for (int i = 0; i < 4; i++) {
        if (w[i] <= 0.0) continue;
        uint b = j[i] * 3u;
        r0 += skins[id].bones[b] * w[i];
        r1 += skins[id].bones[b + 1u] * w[i];
        r2 += skins[id].bones[b + 2u] * w[i];
    }
}

// Everyone is built from the same few meshes; this makes the body their own. All of a person's parts go through it, so hair, glasses
// and hats follow the head they sit on, and what is painted on stays where it belongs because the paint goes by the unshaped position.
// params[2]: width of the head, jaw, chin, length of the nose; [3]: width of the nose, gap between the eyes, brow, lips (all -1..1)
// params[4]: hair on top, at the sides, length, looseness of the shirt; [5]: length of the shirt, width of the legs, age, freckles
// params[7]: xy how far loose cloth and hair trail behind, z how far they are thrown up (body frame, metres)
// params[9]: how the trunk is held, for the folds it makes: twist, bend to the side, left and right arm raised (radians)
vec3 shapeBody(uint id, vec3 p, vec3 n, uint mat, uint style) {
    vec4 a = skins[id].params[2], b = skins[id].params[3], c = skins[id].params[4], d = skins[id].params[5];
    vec2 trail = skins[id].params[7].xy; float lift = skins[id].params[7].z;
    float ax = abs(p.x), sx = p.x < 0.0 ? -1.0 : 1.0;
    if (p.y > 1.48 && ax < 0.24) {
        float y0 = p.y, k = smoothstep(1.49, 1.60, y0), front = smoothstep(0.0, 0.05, p.z);
        p.x *= 1.0 + 0.065 * a.x * k + 0.15 * a.y * smoothstep(1.665, 1.600, y0) * smoothstep(1.50, 1.56, y0);
        p.z += 0.004 * a.x * k * sign(p.z);
        p.y -= 0.010 * a.z * smoothstep(1.625, 1.570, y0) * front * smoothstep(1.52, 1.56, y0);
        p.z += 0.005 * a.z * smoothstep(1.600, 1.565, y0) * front * smoothstep(1.53, 1.56, y0);
        vec2 q = vec2(ax / 0.017, (y0 - 1.642) / 0.022); float nose = exp(-dot(q, q)) * smoothstep(0.085, 0.105, p.z);
        p.z += 0.010 * a.w * nose; p.y -= 0.004 * a.w * nose; p.x += sx * ax * 0.40 * b.x * nose;
        q = vec2((ax - 0.032) / 0.022, (y0 - 1.672) / 0.022); p.x += sx * 0.0030 * b.y * exp(-dot(q, q)) * front;
        q = vec2((ax - 0.028) / 0.030, (y0 - 1.694) / 0.012); p.z += 0.0035 * b.z * exp(-dot(q, q)) * front;
        q = vec2(ax / 0.024, (y0 - 1.602) / 0.012); p.z += 0.0032 * b.w * exp(-dot(q, q)) * front;
        q = vec2((ax - 0.045) / 0.024, (y0 - 1.640) / 0.020); p.xz += vec2(sx, 1.0) * 0.0035 * a.y * exp(-dot(q, q)) * front; // cheeks
    }
    if (mat == 13u) {
        p.y += 0.024 * c.x * smoothstep(1.755, 1.810, p.y);
        p.x *= 1.0 + 0.10 * c.y * smoothstep(1.60, 1.66, p.y);
        float down = smoothstep(1.600, 1.440, p.y);
        p.y -= 0.075 * c.z * down; p.xz += trail * down * 0.8; p.y += lift * down;
    } else if (mat == 12u && style == 0u) { // the shirt
        float low = smoothstep(1.36, 0.96, p.y), body = 1.0 - smoothstep(0.19, 0.27, ax);
        p += n * vec3(1.0, 0.0, 1.0) * c.w * (0.003 + 0.013 * low * body + 0.006 * (1.0 - body));
        float hem = smoothstep(1.10, 0.90, p.y) * body;
        p.y -= (d.x > 0.0 ? 0.060 : 0.035) * d.x * hem; p.xz += trail * hem * (0.35 + c.w); p.y += lift * hem * (0.35 + c.w);
    } else if (mat == 12u && (style == 50u || style == 60u)) {
        float leg = smoothstep(0.93, 0.70, p.y);
        p += n * vec3(1.0, 0.0, 1.0) * d.y * 0.015 * leg;
        if (style == 60u) { float hem = smoothstep(0.78, 0.50, p.y); p.y -= 0.09 * d.x * hem; p.xz += trail * hem * 0.6; p.y += lift * hem * 0.6; }
    } else if (mat == 12u && style == 61u) {
        float hem = smoothstep(0.98, 0.62, p.y);
        p.y -= 0.13 * d.x * hem; p.xz *= 1.05 + 0.16 * max(d.y, 0.0) * hem; p.xz += trail * hem; p.y += lift * hem;
    }
    return p;
}
