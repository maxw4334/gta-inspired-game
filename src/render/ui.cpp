#include "render/ui.h"
#define STB_EASY_FONT_IMPLEMENTATION
#include "stb_easy_font.h"
#include <cstring>

namespace ui {
static std::vector<UIVertex>* V = nullptr;
static float SW = 1, SH = 1, S = 1;

void begin(std::vector<UIVertex>* out, float w, float h, float s) { V = out; SW = w; SH = h; S = s; }
float scale() { return S; }
vec2 screen() { return {SW, SH}; }

static uint8_t c8(float v) { return (uint8_t)std::lround(saturate(v) * 255.f); }
// Overlay is drawn with +y up in clip space; convert top-left pixel coords.
static void vtx(float x, float y, float u, float v, float tu, float tv, vec4 c, uint8_t mode) {
    UIVertex q;
    q.x = x; q.y = y; q.u = u; q.v = v; q.tu = tu; q.tv = tv;
    q.col[0] = c8(c.r); q.col[1] = c8(c.g); q.col[2] = c8(c.b); q.col[3] = c8(c.a);
    q.mode[0] = mode; q.mode[1] = q.mode[2] = q.mode[3] = 0;
    V->push_back(q);
}
static void quadShape(float x, float y, float w, float h, vec4 c, uint8_t mode) {
    vtx(x, y, -1, -1, 0, 0, c, mode); vtx(x + w, y, 1, -1, 0, 0, c, mode); vtx(x + w, y + h, 1, 1, 0, 0, c, mode);
    vtx(x, y, -1, -1, 0, 0, c, mode); vtx(x + w, y + h, 1, 1, 0, 0, c, mode); vtx(x, y + h, -1, 1, 0, 0, c, mode);
}
void rect(float x, float y, float w, float h, vec4 c) { quadShape(x, y, w, h, c, 0); }
void circle(float cx, float cy, float r, vec4 c) { quadShape(cx - r, cy - r, 2 * r, 2 * r, c, 1); }
void ring(float cx, float cy, float r, vec4 c) { quadShape(cx - r, cy - r, 2 * r, 2 * r, c, 2); }

void triangle(vec2 a, vec2 b, vec2 c, vec4 col) {
    vtx(a.x, a.y, 0, 0, 0, 0, col, 0); vtx(b.x, b.y, 0, 0, 0, 0, col, 0); vtx(c.x, c.y, 0, 0, 0, 0, col, 0);
}

static std::vector<char> fontBuf(1 << 18);
float textWidth(const char* s, float size) { return stb_easy_font_width((char*)s) * size / 7.f; }

float text(float x, float y, const char* s, float size, vec4 color, int align, bool shadow) {
    float k = size / 7.f; // stb_easy_font capitals are ~7 units tall
    float w = textWidth(s, size);
    if (align == 1) x -= w * 0.5f; else if (align == 2) x -= w;
    int quads = stb_easy_font_print(0, 0, (char*)s, nullptr, fontBuf.data(), (int)fontBuf.size());
    struct FV { float x, y, z; unsigned char c[4]; };
    auto* fv = (FV*)fontBuf.data();
    for (int pass = shadow ? 0 : 1; pass < 2; pass++) {
        vec4 c = pass == 0 ? vec4(0, 0, 0, color.a * 0.6f) : color;
        float o = pass == 0 ? std::max(1.f, k * 0.6f) : 0.f;
        for (int q = 0; q < quads; q++) {
            FV* p = fv + q * 4;
            float x0 = x + p[0].x * k + o, y0 = y + p[0].y * k + o, x1 = x + p[2].x * k + o, y1 = y + p[2].y * k + o;
            quadShape(x0, y0, x1 - x0, y1 - y0, c, 0);
        }
    }
    return w;
}

void minimap(float cx, float cy, float r, vec2 cuv, float uvr, float rot, float alpha) {
    // Quad corners in screen space; texture coords rotated so "up" on screen = camera heading.
    vec2 corners[4] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    float cs = std::cos(rot), sn = std::sin(rot);
    UIVertex tmp[4];
    for (int i = 0; i < 4; i++) {
        vec2 c = corners[i];
        vec2 t = vec2(c.x * cs - c.y * sn, c.x * sn + c.y * cs) * uvr + cuv;
        size_t before = V->size();
        vtx(cx + c.x * r, cy + c.y * r, c.x, c.y, t.x, t.y, vec4(1, 1, 1, alpha), 3);
        tmp[i] = V->back();
        V->resize(before);
    }
    V->push_back(tmp[0]); V->push_back(tmp[1]); V->push_back(tmp[2]);
    V->push_back(tmp[0]); V->push_back(tmp[2]); V->push_back(tmp[3]);
}

void mapRect(float x, float y, float w, float h, vec2 a, vec2 b, float alpha) {
    vec4 c(1, 1, 1, alpha);
    vtx(x, y, -1, -1, a.x, a.y, c, 4); vtx(x + w, y, 1, -1, b.x, a.y, c, 4); vtx(x + w, y + h, 1, 1, b.x, b.y, c, 4);
    vtx(x, y, -1, -1, a.x, a.y, c, 4); vtx(x + w, y + h, 1, 1, b.x, b.y, c, 4); vtx(x, y + h, -1, 1, a.x, b.y, c, 4);
}
void mapTurned(float x, float y, float w, float h, float ax, float ay, vec2 cuv, float k, float rot, vec4 tint) {
    const float cs = std::cos(rot), sn = std::sin(rot); const vec2 at[6] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y}, {x + w, y + h}, {x, y + h}};
    for (auto& p : at) { const vec2 c = p - vec2(ax, ay); vtx(p.x, p.y, 0, 0, (c.x * cs - c.y * sn) * k + cuv.x, (c.x * sn + c.y * cs) * k + cuv.y, tint, 4); }
}
void sector(vec2 c, float r0, float r1, float a0, float a1, vec4 col) { const int n = std::max(1, (int)std::ceil((a1 - a0) / 0.06f)); for (int i = 0; i < n; i++) { const float a = a0 + (a1 - a0) * i / n, b = a0 + (a1 - a0) * (i + 1) / n; const vec2 p(std::sin(a), -std::cos(a)), q(std::sin(b), -std::cos(b)); triangle(c + p * r0, c + p * r1, c + q * r1, col); triangle(c + p * r0, c + q * r1, c + q * r0, col); } }
}
