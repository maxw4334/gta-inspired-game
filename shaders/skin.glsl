// Skinned people: SkinInstance in src/render/renderer.h.
struct Skin { vec4 bones[96]; vec4 palette[8]; vec4 params[2]; };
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
