#include "game/map_icons.h"
#include "render/ui.h"

namespace {
using LT = LandmarkType;
const vec4 TEAL(0.07f, 0.62f, 0.58f, 1), CORAL(0.93f, 0.33f, 0.34f, 1), GOLD(0.95f, 0.70f, 0.16f, 1), BLUE(0.20f, 0.42f, 0.86f, 1), SLATE(0.36f, 0.41f, 0.50f, 1), INK(0.10f, 0.08f, 0.06f, 1), WHITE(1, 1, 1, 1);
struct Pen { // -1..1 across the icon, y down
    float x, y, r; vec4 fg, bg;
    vec2 at(vec2 p) const { return vec2(x, y) + p * r; }
    void box(float cx, float cy, float w, float h, bool cut = false) const { ui::rect(x + (cx - w * 0.5f) * r, y + (cy - h * 0.5f) * r, w * r, h * r, cut ? bg : fg); }
    void dot(float cx, float cy, float rad, bool cut = false) const { ui::circle(x + cx * r, y + cy * r, rad * r, cut ? bg : fg); }
    void tri(vec2 a, vec2 b, vec2 c, bool cut = false) const { ui::triangle(at(a), at(b), at(c), cut ? bg : fg); }
    void line(vec2 a, vec2 b, float half) const { const vec2 d = glm::normalize(b - a), n = vec2(-d.y, d.x) * half; tri(a + n, b + n, b - n); tri(a + n, b - n, a - n); dot(a.x, a.y, half); dot(b.x, b.y, half); }
    void dollar(float size, bool cut = false) const { ui::text(x, y - size * r * 0.5f, "$", size * r, cut ? bg : fg, 1, false); }
};
bool buys(const Landmark& l) { return l.name.rfind("Fence - ", 0) == 0; }

void picture(const Pen& p, const Landmark& l) {
    if (buys(l)) { p.dot(0, 0.16f, 0.46f); p.tri({-0.30f, -0.56f}, {0.30f, -0.56f}, {0, 0.f}); Pen q = p; q.y += 0.17f * p.r; q.dollar(0.52f, true); return; } // a bag of money
    switch (l.type) {
    case LT::Safehouse: p.tri({-0.68f, 0.f}, {0, -0.62f}, {0.68f, 0.f}); p.box(0, 0.27f, 0.90f, 0.56f); p.box(0, 0.36f, 0.24f, 0.38f, true); break;
    case LT::Garage:
        if (l.garage == 3) { for (int i = 0; i < 8; i++) { const float a = i * PI / 4; const vec2 d(std::cos(a), std::sin(a)), n(-d.y, d.x); p.tri(d * 0.36f - n * 0.18f, d * 0.36f + n * 0.18f, d * 0.68f + n * 0.12f); } p.dot(0, 0, 0.46f); p.dot(0, 0, 0.15f, true); break; } // a saw blade
        if (l.garage == 4) { p.tri({-0.68f, -0.12f}, {0, -0.58f}, {0.68f, -0.12f}); p.box(0, 0.20f, 1.0f, 0.68f); for (float y : {0.08f, 0.26f, 0.44f}) p.box(0, y, 0.66f, 0.07f, true); break; }
        p.line({-0.40f, 0.44f}, {0.20f, -0.18f}, 0.13f); p.dot(0.28f, -0.28f, 0.31f); p.dot(0.42f, -0.43f, 0.19f, true); break; // a wrench
    case LT::GunShop: p.box(-0.04f, -0.20f, 1.12f, 0.30f); p.tri({0.12f, -0.08f}, {0.52f, -0.08f}, {0.56f, 0.50f}); p.tri({0.12f, -0.08f}, {0.56f, 0.50f}, {0.26f, 0.50f}); p.box(-0.05f, 0.04f, 0.20f, 0.18f); break;
    case LT::Clothes: p.box(0, 0.12f, 0.56f, 0.88f); p.tri({-0.28f, -0.32f}, {-0.72f, 0.02f}, {-0.28f, 0.12f}); p.tri({0.28f, -0.32f}, {0.72f, 0.02f}, {0.28f, 0.12f}); p.dot(0, -0.36f, 0.15f, true); break;
    case LT::CarDealer: p.box(0, 0.10f, 1.18f, 0.34f); p.tri({-0.44f, -0.06f}, {-0.24f, -0.42f}, {0.44f, -0.06f}); p.tri({-0.24f, -0.42f}, {0.24f, -0.42f}, {0.44f, -0.06f}); for (float s : {-0.33f, 0.33f}) { p.dot(s, 0.28f, 0.20f, true); p.dot(s, 0.28f, 0.14f); } break;
    case LT::Hospital: case LT::Pharmacy: p.box(0, 0, 0.34f, 1.05f); p.box(0, 0, 1.05f, 0.34f); break;
    case LT::Burger: p.dot(0, -0.02f, 0.54f); p.box(0, 0.32f, 1.2f, 0.60f, true); p.box(0, 0.11f, 1.10f, 0.11f); p.box(0, 0.34f, 1.04f, 0.20f); break;
    case LT::Diner: p.box(-0.10f, 0.02f, 0.68f, 0.62f); p.dot(0.30f, -0.02f, 0.22f); p.dot(0.30f, -0.02f, 0.11f, true); p.box(-0.10f, 0.46f, 0.94f, 0.12f); break;
    case LT::GasStation: p.box(-0.16f, 0.04f, 0.58f, 1.02f); p.box(-0.16f, -0.20f, 0.36f, 0.26f, true); p.line({0.18f, -0.12f}, {0.42f, 0.04f}, 0.06f); p.line({0.42f, 0.04f}, {0.42f, 0.40f}, 0.06f); break;
    case LT::Electronics: p.box(0, -0.10f, 1.08f, 0.72f); p.box(0, -0.10f, 0.84f, 0.48f, true); p.box(0, 0.38f, 0.56f, 0.12f); break;
    case LT::Barber: p.line({-0.32f, -0.54f}, {0.22f, 0.26f}, 0.08f); p.line({0.32f, -0.54f}, {-0.22f, 0.26f}, 0.08f); for (float s : {-0.30f, 0.30f}) { p.dot(s, 0.40f, 0.21f); p.dot(s, 0.40f, 0.10f, true); } break;
    case LT::Sneakers: p.box(-0.30f, -0.06f, 0.40f, 0.52f); p.tri({-0.12f, -0.12f}, {0.62f, 0.20f}, {-0.12f, 0.24f}); p.box(0.04f, 0.28f, 1.12f, 0.18f); break;
    case LT::Hats: p.dot(-0.08f, 0.02f, 0.44f); p.box(0, 0.36f, 1.3f, 0.50f, true); p.box(0.14f, 0.13f, 1.10f, 0.15f); break;
    case LT::Tattoo: p.dot(0, 0.18f, 0.38f); p.tri({-0.34f, 0.04f}, {0, -0.64f}, {0.34f, 0.04f}); break;
    case LT::Store: p.box(0, 0.22f, 0.92f, 0.52f); p.line({-0.32f, 0}, {-0.12f, -0.50f}, 0.06f); p.line({0.32f, 0}, {0.12f, -0.50f}, 0.06f); for (float s : {-0.22f, 0.f, 0.22f}) p.box(s, 0.24f, 0.07f, 0.30f, true); break;
    case LT::Payday: p.dollar(1.05f); break;
    case LT::Bank: p.tri({-0.66f, -0.18f}, {0, -0.62f}, {0.66f, -0.18f}); for (float s : {-0.38f, 0.f, 0.38f}) p.box(s, 0.10f, 0.17f, 0.46f); p.box(0, 0.44f, 1.16f, 0.16f); break;
    case LT::Police: p.box(0, -0.16f, 0.88f, 0.66f); p.tri({-0.44f, 0.16f}, {0.44f, 0.16f}, {0, 0.68f}); p.dot(0, -0.04f, 0.17f, true); break;
    case LT::Fire: p.dot(0, 0.20f, 0.42f); p.tri({-0.40f, 0.10f}, {0.10f, -0.68f}, {0.40f, 0.10f}); p.dot(0, 0.32f, 0.19f, true); break;
    case LT::Nightclub: p.line({0.16f, -0.50f}, {0.16f, 0.34f}, 0.06f); p.dot(-0.04f, 0.36f, 0.24f); p.line({0.16f, -0.48f}, {0.48f, -0.26f}, 0.09f); break;
    case LT::Motel: p.box(0, 0.20f, 1.12f, 0.22f); p.box(-0.50f, 0.06f, 0.12f, 0.80f); p.box(0.50f, 0.30f, 0.12f, 0.34f); p.dot(-0.24f, -0.06f, 0.15f); p.box(0.18f, 0.0f, 0.56f, 0.18f); break;
    case LT::Construction: p.line({-0.22f, 0.54f}, {-0.22f, -0.50f}, 0.08f); p.line({-0.54f, -0.36f}, {0.54f, -0.36f}, 0.07f); p.line({0.38f, -0.36f}, {0.38f, 0.02f}, 0.04f); p.box(0.38f, 0.12f, 0.26f, 0.20f); break;
    case LT::Docks: p.dot(0, -0.44f, 0.19f); p.dot(0, -0.44f, 0.09f, true); p.line({0, -0.26f}, {0, 0.50f}, 0.07f); p.line({-0.26f, -0.08f}, {0.26f, -0.08f}, 0.06f); p.line({-0.50f, 0.18f}, {0, 0.52f}, 0.07f); p.line({0.50f, 0.18f}, {0, 0.52f}, 0.07f); break;
    case LT::Mansion: p.tri({-0.40f, -0.18f}, {0, -0.58f}, {0.40f, -0.18f}); p.box(0, 0.14f, 1.22f, 0.56f); for (float s : {-0.40f, 0.f, 0.40f}) p.box(s, 0.18f, 0.14f, 0.30f, true); break;
    case LT::Airstrip: p.line({0, -0.56f}, {0, 0.48f}, 0.10f); p.tri({-0.70f, 0.18f}, {0, -0.24f}, {0.70f, 0.18f}); p.tri({-0.28f, 0.60f}, {0, 0.34f}, {0.28f, 0.60f}); break;
    default: p.dot(0, 0, 0.3f); break;
    }
}
}

namespace mapicon {
static const vec4 KINDS[SERVICES] = {{0.93f, 0.33f, 0.34f, 1}, {0.80f, 0.32f, 0.82f, 1}, {0.90f, 0.48f, 0.14f, 1}, {0.24f, 0.72f, 0.34f, 1}, {0.07f, 0.62f, 0.58f, 1}, {0.95f, 0.70f, 0.16f, 1}, {0.22f, 0.58f, 0.92f, 1}};
int service(const Landmark& l) { if (buys(l)) return DropOff; if (l.type == LT::GasStation) return Gas; if (l.type != LT::Garage) return -1; return l.garage == 4 ? Storage : l.garage == 3 ? DropOff : l.garage == 0 ? PayNSpray : ModShop; }
const char* serviceName(int k) { static const char* N[SERVICES] = {"Mod shop", "Respray and repair", "Gas station", "EV charging", "Garage", "Drop-off", "Car wash"}; return N[k]; }
void service(int k, float x, float y, float r, bool chosen) {
    const vec4 c = KINDS[k]; ui::circle(x, y, r + (chosen ? 3.f : 1.8f) * ui::scale(), chosen ? WHITE : vec4(0.03f, 0.04f, 0.06f, 0.92f)); ui::circle(x, y, r, c); const Pen p{x, y, r * 0.78f, k == DropOff ? INK : WHITE, c}; Landmark l{}; l.type = LT::Garage;
    switch (k) {
    case PayNSpray: p.box(-0.10f, 0.20f, 0.52f, 0.86f); p.box(-0.10f, -0.32f, 0.30f, 0.16f); p.box(-0.10f, -0.48f, 0.16f, 0.14f); p.box(-0.10f, 0.14f, 0.52f, 0.12f, true); for (vec2 d : {vec2(0.30f, -0.50f), vec2(0.52f, -0.62f), vec2(0.52f, -0.38f)}) p.dot(d.x, d.y, 0.09f); break; // a spray can
    case EvCharger: p.tri({0.20f, -0.66f}, {-0.40f, 0.10f}, {0.06f, 0.10f}); p.tri({-0.20f, 0.68f}, {0.40f, -0.10f}, {-0.06f, -0.10f}); break; // a bolt
    case CarWash: p.box(0, 0.30f, 1.06f, 0.30f); p.tri({-0.40f, 0.16f}, {-0.20f, -0.14f}, {0.40f, 0.16f}); p.tri({-0.20f, -0.14f}, {0.20f, -0.14f}, {0.40f, 0.16f}); for (float s : {-0.38f, 0.f, 0.38f}) { p.dot(s, -0.38f, 0.09f); p.tri({s - 0.08f, -0.42f}, {s + 0.08f, -0.42f}, {s, -0.64f}); } break;
    case Gas: l.type = LT::GasStation; picture(p, l); break;
    default: l.garage = k == Storage ? 4 : k == DropOff ? 3 : 1; picture(p, l); break; }
}
vec4 family(const Landmark& l) {
    if (buys(l)) return GOLD;
    switch (l.type) {
    case LT::Safehouse: return TEAL;
    case LT::Garage: return l.garage == 4 ? TEAL : l.garage == 3 ? GOLD : CORAL;
    case LT::Bank: case LT::Payday: return GOLD;
    case LT::Police: case LT::Fire: case LT::Hospital: return BLUE;
    case LT::Nightclub: case LT::Motel: case LT::Construction: case LT::Docks: case LT::Mansion: case LT::Airstrip: case LT::Bar: return SLATE;
    default: return CORAL;
    }
}
void draw(const Landmark& l, float x, float y, float r, bool chosen) {
    if (const int k = service(l); k >= 0 && !buys(l)) { service(k, x, y, r, chosen); return; }
    const vec4 c = family(l); ui::circle(x, y, r + (chosen ? 3.f : 1.8f) * ui::scale(), chosen ? WHITE : vec4(0.03f, 0.04f, 0.06f, 0.92f)); ui::circle(x, y, r, c); picture({x, y, r * 0.78f, c.g > 0.6f && c.r > 0.8f ? INK : WHITE, c}, l);
}
void car(float x, float y, float r) { ui::circle(x, y, r + 1.8f * ui::scale(), vec4(0.03f, 0.04f, 0.06f, 0.92f)); ui::circle(x, y, r, TEAL); Landmark l{}; l.type = LT::CarDealer; picture({x, y, r * 0.78f, WHITE, TEAL}, l); }
void pin(float x, float y, float r, bool mainJob, bool ready) {
    const vec4 c = mainJob ? vec4(1.f, 0.35f, 0.68f, 1) : vec4(0.58f, 0.36f, 0.94f, 1), rim(0.05f, 0.03f, 0.07f, 0.95f); const float up = r * 1.55f, e = 2.f * ui::scale();
    ui::circle(x, y - up, r + e, rim); ui::triangle({x - r * 0.80f - e, y - up + r * 0.55f}, {x + r * 0.80f + e, y - up + r * 0.55f}, {x, y + e}, rim); ui::circle(x, y - up, r, c); ui::triangle({x - r * 0.80f, y - up + r * 0.55f}, {x + r * 0.80f, y - up + r * 0.55f}, {x, y - e * 0.6f}, c);
    if (ready) { ui::circle(x, y - up, r * 0.62f, rim); ui::circle(x, y - up, r * 0.34f, c); } else ui::circle(x, y - up, r * 0.42f, WHITE);
}
}
