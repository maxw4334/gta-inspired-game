// Generates the car models. The lower body is one continuous skin wrapped round the plan outline of the car, so
// lamps, grilles and seams can be laid on it anywhere, corners included. The glasshouse is a second skin standing on
// it, split into pillars and panes, with a cabin inside.
#include "game/car_mesh.h"
#include "game/vehicle.h"

namespace {

const vec3 WHITE(1), BLACK = rgb(0x0e0f10), RUBBER = rgb(0x17181a), DARK = rgb(0x3a3c40), CHROME = rgb(0xc8ccd0), STEEL = rgb(0x8a8e94);

struct Knot { float z, y; };            // z -1 rear .. 1 front, y metres above the road

struct Shape {
    std::vector<Knot> top;              // height of the bonnet, waistline and boot along the car
    float za0, za1, zc1, zc0;           // glasshouse: windscreen foot, roof front, roof rear, rear window foot
    float roof;                         // roof height
    float roofIn;                       // how far the roof edge sits in from the car's side
    float bowF, bowR;                   // curve of nose and tail seen from above
    float cornF, cornR;                 // corner rounding
    float leanF, leanR;                 // how far nose and tail lean back at the top
    float waist;                        // side: how much it pulls in above the crease
    float flare;                        // wheel-arch bulge
    float archGap;                      // tyre to arch
    std::vector<vec2> panes;            // side windows, 1 = windscreen post .. 2 = rear post
    float sill;                         // bottom edge above the road
    float shelf = .075f;                // flat strip between the flank and the side glass
    float edge = .040f;                 // rounding where the flank turns into the bonnet
    float upright = .25f;               // 1: side windows keep vertical edges however steep the windscreen
};

struct Pt { vec3 p, n; };

float smoothTable(const std::vector<Knot>& t, float z) { // monotone-ish cubic through the knots
    size_t i = 1;
    while (i + 1 < t.size() && z > t[i].z) i++;
    const Knot &a = t[i - 1], &b = t[i];
    float w = saturate((z - a.z) / (b.z - a.z));
    auto slope = [&](size_t k) {
        if (k == 0 || k + 1 >= t.size()) return 0.f;
        float l = (t[k].y - t[k - 1].y) / (t[k].z - t[k - 1].z), r = (t[k + 1].y - t[k].y) / (t[k + 1].z - t[k].z);
        return l * r <= 0 ? 0.f : 2.f * l * r / (l + r);
    };
    float h = b.z - a.z, m0 = i == 1 ? (b.y - a.y) / h : slope(i - 1), m1 = i + 1 == t.size() ? (b.y - a.y) / h : slope(i);
    float w2 = w * w, w3 = w2 * w;
    return (2 * w3 - 3 * w2 + 1) * a.y + (w3 - 2 * w2 + w) * h * m0 + (-2 * w3 + 3 * w2) * b.y + (w3 - w2) * h * m1;
}

template <size_t N> float table(const float (&t)[N][2], float x) {
    if (x <= t[0][0]) return t[0][1];
    for (size_t i = 1; i < N; i++) if (x < t[i][0]) return lerpf(t[i - 1][1], t[i][1], smoothstepf(t[i - 1][0], t[i][0], x) * 0.5f + 0.5f * (x - t[i - 1][0]) / (t[i][0] - t[i - 1][0]));
    return t[N - 1][1];
}

class CarBuilder {
public:
    CarBuilder(const VehicleDef& def, CarMeshes& o, int lod) : d(def), out(o), lowDetail(lod > 0), W(def.size.x), L(def.size.z) {
        ground = -(d.size.y - d.clearance) * 0.5f - d.clearance;
        s = shapeFor(d);
        if (is("van")) { s.shelf = .030f; s.edge = .018f; s.upright = 1.f; }
        if (is("suv")) { s.shelf = .050f; s.upright = .85f; }
        if (is("pickup")) s.upright = .7f;
        // variations: the same way of building, other proportions
        auto glass = [&](float a, float b, float c, float e) { s.za0 = a; s.za1 = b; s.zc1 = c; s.zc0 = e; };
        if (form("hatch")) { glass(.50f, .20f, -.76f, -.925f); s.top = {{-1, .93f}, {-.93f, .995f}, {-.6f, .99f}, {-.2f, .955f}, {.1f, .935f}, {.48f, .935f}, {.76f, .86f}, {.93f, .77f}, {1, .67f}}; s.panes = {{1.07f, 1.46f}, {1.50f, 1.88f}}; s.leanR = .035f; s.cornF = .32f; }
        if (form("wagon")) { glass(.42f, .12f, -.84f, -.945f); s.top[0].y = .92f; s.panes = {{1.06f, 1.38f}, {1.42f, 1.68f}, {1.72f, 1.92f}}; s.leanR = .035f; }
        if (form("coupe")) { glass(.36f, .02f, -.36f, -.80f); s.top = {{-1, .88f}, {-.92f, .95f}, {-.62f, .965f}, {-.25f, .90f}, {.1f, .875f}, {.36f, .885f}, {.72f, .825f}, {.92f, .745f}, {1, .655f}}; s.panes = {{1.07f, 1.48f}, {1.52f, 1.86f}}; s.flare += .012f; }
        if (form("classic")) { glass(.26f, .09f, -.28f, -.50f); s.top = {{-1, .88f}, {-.95f, .975f}, {-.6f, .965f}, {-.2f, .945f}, {.1f, .94f}, {.30f, .95f}, {.72f, .945f}, {.93f, .91f}, {1, .82f}}; s.cornF = .14f; s.cornR = .12f; s.leanF = -.02f; s.waist = .04f; s.panes = {{1.07f, 1.58f}, {1.62f, 1.74f}}; }
        if (form("minivan")) { glass(.66f, .30f, -.86f, -.955f); s.top = {{-1, 1.02f}, {-.9f, 1.07f}, {-.3f, 1.06f}, {.2f, 1.04f}, {.62f, 1.04f}, {.82f, 1.00f}, {.95f, .955f}, {1, .85f}}; s.cornF = .34f; s.panes = {{1.05f, 1.42f}, {1.46f, 1.70f}, {1.74f, 1.93f}}; }
        if (form("crossover")) { glass(.44f, .14f, -.70f, -.93f); s.cornF = .32f; s.cornR = .28f; }
        if (form("wedge")) { glass(.475f, .06f, -.24f, -.84f); s.top = {{-1, .82f}, {-.90f, .885f}, {-.62f, .90f}, {-.25f, .82f}, {.1f, .812f}, {.40f, .812f}, {.58f, .782f}, {.74f, .725f}, {.86f, .655f}, {.94f, .580f}, {1, .50f}}; s.cornF = .52f; s.waist += .02f; s.panes = {{1.07f, 1.49f}, {1.53f, 1.70f}}; }
        if (form("box")) { glass(.665f, .53f, .14f, .115f); s.top = {{-1, 1.15f}, {0, 1.15f}, {.4f, 1.15f}, {.66f, 1.14f}, {.86f, 1.10f}, {.96f, 1.02f}, {1, .90f}}; s.panes = {{1.06f, 1.88f}}; }
        if (form("dune")) { for (auto& k : s.top) k.y += .07f; s.sill += .13f; s.archGap += .035f; s.flare += .035f; }
        if (form("fast")) { glass(.47f, .09f, -.26f, -.87f); s.top = {{-1, .90f}, {-.93f, .985f}, {-.70f, .985f}, {-.3f, .94f}, {.1f, .90f}, {.45f, .89f}, {.75f, .82f}, {.92f, .735f}, {1, .64f}}; s.panes = {{1.07f, 1.45f}, {1.49f, 1.88f}}; s.leanR = .045f; s.cornF = .42f; s.cornR = .32f; }
        if (form("boxy")) { glass(.36f, .27f, -.885f, -.955f); s.top = {{-1, 1.11f}, {-.9f, 1.13f}, {-.2f, 1.13f}, {.36f, 1.13f}, {.80f, 1.11f}, {.95f, 1.08f}, {1, 1.03f}}; s.panes = {{1.05f, 1.36f}, {1.40f, 1.68f}, {1.72f, 1.94f}}; s.bowF = .03f; s.cornF = .13f; s.cornR = .11f; s.leanF = .015f; s.waist = .015f; s.roofIn = .12f; s.shelf = .035f; s.flare = .055f; s.upright = 1.f; s.edge = .035f; }
        if (form("slope")) { glass(.42f, .08f, -.30f, -.90f); s.top = {{-1, 1.09f}, {-.93f, 1.17f}, {-.6f, 1.17f}, {-.2f, 1.12f}, {.2f, 1.09f}, {.42f, 1.085f}, {.76f, 1.03f}, {.93f, .95f}, {1, .85f}}; s.panes = {{1.06f, 1.46f}, {1.50f, 1.86f}}; s.cornF = .34f; s.cornR = .28f; s.leanF = .10f; s.roofIn = .28f; s.flare = .06f; }
        if (form("grand")) { glass(.44f, .27f, -.90f, -.965f); s.top = {{-1, 1.13f}, {-.9f, 1.17f}, {-.3f, 1.16f}, {.42f, 1.15f}, {.80f, 1.11f}, {.95f, 1.06f}, {1, .98f}}; s.panes = {{1.05f, 1.34f}, {1.38f, 1.67f}, {1.71f, 1.94f}}; s.bowF = .06f; s.cornF = .18f; s.cornR = .15f; s.leanF = .03f; s.roofIn = .17f; }
        if (form("micro")) { glass(.62f, .26f, -.74f, -.925f); s.top = {{-1, .90f}, {-.92f, .985f}, {-.4f, .975f}, {.1f, .955f}, {.60f, .955f}, {.80f, .885f}, {.94f, .785f}, {1, .67f}}; s.panes = {{1.07f, 1.535f}, {1.575f, 1.87f}}; s.cornF = .44f; s.cornR = .36f; s.leanR = .05f; }
        if (form("pony")) { glass(.31f, .00f, -.34f, -.82f); s.top = {{-1, .90f}, {-.92f, .975f}, {-.62f, .985f}, {-.25f, .92f}, {.1f, .895f}, {.32f, .905f}, {.72f, .865f}, {.92f, .785f}, {1, .69f}}; s.panes = {{1.07f, 1.455f}, {1.50f, 1.76f}}; s.cornF = .28f; s.leanF = .06f; s.waist = .06f; s.flare = .055f; }
        if (form("mid")) { glass(.53f, .13f, -.16f, -.58f); s.top = {{-1, .87f}, {-.90f, .945f}, {-.6f, .935f}, {-.3f, .87f}, {.1f, .825f}, {.50f, .815f}, {.70f, .745f}, {.88f, .635f}, {1, .52f}}; s.panes = {{1.07f, 1.61f}}; s.cornF = .40f; s.waist = .07f; s.flare = .06f; }
        if (form("pixel")) { glass(.50f, .17f, -.68f, -.905f); s.top = {{-1, .98f}, {-.94f, 1.05f}, {-.5f, 1.04f}, {0, 1.00f}, {.50f, .985f}, {.80f, .935f}, {.95f, .875f}, {1, .81f}}; s.panes = {{1.06f, 1.42f}, {1.46f, 1.74f}, {1.78f, 1.91f}}; s.bowF = .07f; s.cornF = .20f; s.cornR = .15f; s.leanF = .05f; s.edge = .030f; s.waist = .035f; s.flare = .045f; s.roofIn = .24f; }
        if (form("sweep")) { glass(.47f, .10f, -.56f, -.91f); s.top = {{-1, 1.00f}, {-.93f, 1.075f}, {-.6f, 1.075f}, {-.2f, 1.03f}, {.2f, 1.00f}, {.47f, .99f}, {.78f, .92f}, {.94f, .84f}, {1, .75f}}; s.panes = {{1.06f, 1.42f}, {1.46f, 1.86f}}; s.cornF = .36f; s.cornR = .28f; s.leanF = .10f; s.leanR = .06f; s.roofIn = .26f; }
        if (form("family")) { glass(.43f, .15f, -.82f, -.95f); s.top = {{-1, 1.06f}, {-.92f, 1.12f}, {-.3f, 1.10f}, {.2f, 1.08f}, {.43f, 1.07f}, {.78f, 1.02f}, {.94f, .95f}, {1, .86f}}; s.panes = {{1.05f, 1.36f}, {1.40f, 1.68f}, {1.72f, 1.93f}}; s.cornF = .28f; s.cornR = .20f; s.leanF = .06f; }
        if (form("nineties")) { glass(.37f, .11f, -.36f, -.655f); s.top = {{-1, .90f}, {-.95f, .975f}, {-.66f, .985f}, {-.3f, .945f}, {.1f, .93f}, {.37f, .93f}, {.74f, .885f}, {.94f, .815f}, {1, .73f}}; s.bowF = .09f; s.bowR = .06f; s.cornF = .22f; s.cornR = .18f; s.leanF = .03f; s.leanR = .02f; s.waist = .035f; s.flare = .025f; s.edge = .034f; s.roofIn = .26f; }
        if (form("barge")) { glass(.33f, .13f, -.37f, -.545f); s.top = {{-1, .93f}, {-.965f, 1.00f}, {-.55f, 1.01f}, {-.2f, .965f}, {.1f, .955f}, {.33f, .955f}, {.76f, .915f}, {.955f, .865f}, {1, .79f}}; s.bowF = .05f; s.bowR = .04f; s.cornF = .16f; s.cornR = .13f; s.leanF = .015f; s.leanR = .01f; s.waist = .025f; s.flare = .012f; s.edge = .032f; s.roofIn = .24f; }
        if (form("avant")) { glass(.42f, .10f, -.72f, -.935f); s.top[0].y = .93f; s.panes = {{1.06f, 1.38f}, {1.42f, 1.68f}, {1.72f, 1.90f}}; s.leanR = .045f; s.flare = .045f; s.cornF = .30f; }
        if (form("station")) { glass(.47f, .405f, -.955f, -.985f); s.top = {{-1, 1.17f}, {-.5f, 1.17f}, {.47f, 1.17f}, {.80f, 1.155f}, {.96f, 1.13f}, {1, 1.09f}}; s.panes = {{1.04f, 1.33f}, {1.37f, 1.64f}, {1.68f, 1.95f}}; s.bowF = .02f; s.bowR = .02f; s.cornF = .08f; s.cornR = .07f; s.leanF = 0; s.leanR = 0; s.waist = .006f; s.roofIn = .095f; s.shelf = .030f; s.flare = .020f; s.edge = .024f; s.upright = 1.f; }
        if (form("lakeland")) { glass(.545f, .17f, -.70f, -.935f); s.top = {{-1, 1.02f}, {-.95f, 1.10f}, {-.72f, 1.125f}, {-.35f, 1.06f}, {.05f, 1.005f}, {.40f, .985f}, {.56f, .965f}, {.80f, .885f}, {.94f, .795f}, {1, .70f}}; s.panes = {{1.06f, 1.40f}, {1.44f, 1.70f}, {1.735f, 1.86f}}; s.bowF = .13f; s.bowR = .07f; s.cornF = .40f; s.cornR = .24f; s.leanF = .09f; s.leanR = .05f; s.roofIn = .25f; s.waist = .05f; s.flare = .055f; } // long in the wheelbase, a screen far forward, the waist climbing to a short tail
        if (form("facet")) { glass(.80f, .10f, .06f, -.90f); s.top = {{-1, 1.235f}, {-.93f, 1.25f}, {-.5f, 1.215f}, {0, 1.17f}, {.5f, 1.115f}, {.80f, 1.07f}, {.97f, 1.035f}, {1, 1.01f}}; s.panes = {{1.13f, 1.44f}, {1.455f, 1.66f}}; s.bowF = .02f; s.bowR = .01f; s.cornF = .07f; s.cornR = .05f; s.leanF = .02f; s.leanR = .01f; s.waist = .055f; s.flare = .0f; s.archGap = .065f; s.edge = .012f; s.shelf = .012f; s.roofIn = .22f; s.sill = .36f; s.upright = .6f; } // straight lines: up to one ridge over the front seats, and down again
        if (form("touring")) { glass(.40f, .07f, -.36f, -.80f); s.top = {{-1, .90f}, {-.94f, .985f}, {-.70f, .995f}, {-.3f, .935f}, {.1f, .905f}, {.40f, .905f}, {.74f, .855f}, {.93f, .775f}, {1, .68f}}; s.panes = {{1.07f, 1.44f}, {1.48f, 1.80f}, {1.83f, 1.89f}}; s.bowF = .12f; s.cornF = .30f; s.cornR = .26f; s.leanF = .05f; s.waist = .045f; s.flare = .035f; }
        if (form("commuter")) { glass(.43f, .11f, -.37f, -.745f); s.top = {{-1, .93f}, {-.94f, 1.01f}, {-.68f, 1.015f}, {-.3f, .955f}, {.1f, .925f}, {.43f, .92f}, {.74f, .855f}, {.93f, .755f}, {1, .65f}}; s.panes = {{1.07f, 1.45f}, {1.49f, 1.85f}}; s.bowF = .15f; s.cornF = .36f; s.cornR = .28f; s.leanF = .09f; s.waist = .06f; }
        if (form("arch")) { glass(.66f, .17f, -.42f, -.915f); s.top = {{-1, .99f}, {-.94f, 1.085f}, {-.72f, 1.075f}, {-.3f, 1.00f}, {.1f, .955f}, {.50f, .935f}, {.68f, .90f}, {.85f, .815f}, {.95f, .735f}, {1, .645f}}; s.panes = {{1.08f, 1.52f}, {1.56f, 1.83f}}; s.bowF = .15f; s.cornF = .36f; s.cornR = .22f; s.leanF = .08f; s.leanR = .02f; s.roofIn = .27f; } // one arch from the nose to a cut-off tail
        if (form("dart")) { glass(.70f, .05f, -.16f, -.92f); s.top = {{-1, .94f}, {-.94f, 1.02f}, {-.70f, 1.01f}, {-.3f, .945f}, {.1f, .90f}, {.45f, .875f}, {.70f, .825f}, {.88f, .735f}, {.96f, .66f}, {1, .585f}}; s.panes = {{1.09f, 1.575f}, {1.615f, 1.83f}}; s.bowF = .17f; s.cornF = .42f; s.cornR = .28f; s.leanF = .12f; s.leanR = .05f; s.roofIn = .27f; s.waist = .06f; s.flare = .055f; }
        s.flare += d.flare; s.archGap -= std::min(.012f, d.flare * .3f);
        ringF = s.za0 * L * 0.5f; ringR = s.zc0 * L * 0.5f;
        s.upright = std::max(s.upright, .92f); // the pillars behind the doors stand straight, or a door could not close against them
        makeOutline();
        makeGlasshouse();
        placeDoors();
    }
    void build() {
        body(); arches(); underside(); glasshouse();
        out.lamp0 = (uint32_t)out.trim.verts.size(); lamps(); out.lamp1 = (uint32_t)out.trim.verts.size();
        int seen[4]{};
        for (uint32_t i = out.lamp0; i < out.lamp1; i++) {
            const Vertex& v = out.trim.verts[i];
            if (v.params[0] != MAT_EMISSIVE) continue;
            int k = (v.pos[2] > 0 ? 0 : 2) + (v.pos[0] > 0 ? 0 : 1);
            out.lampAt[k] += vec3(v.pos[0], v.pos[1], v.pos[2]); seen[k]++;
        }
        for (int k = 0; k < 4; k++) if (seen[k]) out.lampAt[k] /= (float)seen[k];
        front(); rear(); sides(); extras();
        out.cabinF = ringF; out.cabinR = ringR;
        if (!lowDetail) { cabin(); doorEdges(); splitDoors(); }
    }
    vec3 seat() const { return seatPos; }
    vec3 lightBar() const { return barPos; }
    // Where to look out from: low and far enough forward that the edge of the roof stays out of the middle of the view.
    vec3 eye() const {
        vec3 e = seatPos + vec3(0, 0.66f, 0.05f), top(0, 0, -1e9f);
        for (float q = 0; q < 0.95f; q += 0.01f) if (vec3 p = houseP(q, 0.94f); p.x <= seatPos.x) top = p; // above the driver
        if (top.z < -1e8f) return e;
        for (float k = 0; k <= 1.f; k += 0.05f) {
            e = seatPos + vec3(0, 0.66f - 0.08f * k, 0.05f + 0.17f * k);
            if (std::atan2(top.y - 0.02f - e.y, std::max(top.z - e.z, 0.01f)) > 0.45f) break;
        }
        return e;
    }
    // Where a spoiler goes: on the edge of the boot, or of the roof where there is no boot.
    void spoilerSpot() {
        if (is("pickup") || form("box") || form("dune") || d.colors.size() < 2) return;
        const bool roof = is("van") || (is("suv") && !form("slope")) || form("hatch") || form("wagon") || form("avant") || form("micro");
        const float z = roof ? s.zc1 * L * .5f + .04f : -L * .5f + .20f;
        out.spoilerAt = vec3(0, roof ? Y(s.roof) - .01f : topAt(z), z);
        out.spoilerHalf = roof ? W * .5f - s.roofIn - .05f : W * .5f - .17f;
    }
    float drop() const { return seatPos.y - (Y(s.sill) + 0.05f); }

private:
    const VehicleDef& d;
    CarMeshes& out;
    bool lowDetail;
    vec3 barPos{0};
    float W, L, ground, ringF, ringR;
    Shape s;
    vec3 seatPos{0.38f, 0, 0};
    float doorF = 0, doorB = 0, doorLo = 0;    // front doors: front and rear edge, bottom edge
    size_t doorPane = 0;                       // which of the side windows is in the front door
    float doorQ = 1.5f, doorR = 0;             // the pillar they close against, as a place on the glasshouse; rear edge of the rear doors, at the waist
    std::vector<vec2> rearLine;                // the rear edge of the rear doors from the waist down (z, metres up)
    bool fourDoors() const { return (sedanLike() && !form("coupe") && !form("micro")) || is("suv") || (is("pickup") && !form("box")); }
    bool framedGlass() const { return fourDoors() || is("van") || form("box") || form("micro"); } // the others have windows without a frame
    // Everything about the doors follows from the windows: a door ends under the middle of the pillar behind its glass.
    void placeDoors() {
        const float R = d.wheelRadius + s.archGap;
        auto behind = [&](size_t i) { return i + 1 < s.panes.size() ? (s.panes[i].y + s.panes[i + 1].x) * .5f : s.panes[i].y + .045f / std::max(ringF - ringR, .5f); };
        doorF = std::min({lerpf(ringF, d.wheelbase * .5f - d.wheelRadius, .55f), ringF + .20f, d.wheelbase * .5f - R - .03f});
        doorLo = Y(s.sill + .075f);
        auto along_ = [&](float z) { float a = 1.f, b = 2.f; for (int i = 0; i < 18; i++) { float m = (a + b) * .5f; if (houseP(m, .03f).z > z) a = m; else b = m; } return a; };
        // No glass of the door may reach out ahead of its hinges: a fixed little window there, or a wider post where it is only a hand's breadth.
        if (const float over = houseP(s.panes[0].x, .03f).z - doorF; over > .02f) {
            const float q = along_(doorF), end = s.panes[0].y;
            if (over > .20f) { s.panes[0].y = q - .010f; s.panes.insert(s.panes.begin() + 1, vec2(q + .012f, end)); doorPane = 1; }
            else s.panes[0].x = q + .004f;
        }
        doorQ = behind(doorPane); doorB = houseP(doorQ, .03f).z;
        doorR = is("pickup") ? ringR + .06f : std::max(houseP(behind(std::min<size_t>(doorPane + 1, s.panes.size() - 1)), .03f).z, -d.wheelbase * .5f - R * .35f);
        if (getenv("BK_DOORS")) LOGI("doors %-9s length %.2f, pillar %.2f to %.2f at the roof, rear door %.2f", d.id.c_str(), doorF - doorB, doorB, houseP(doorQ, .94f).z, fourDoors() ? doorB - doorR : 0.f);
    }

    // ------------------------------------------------------------ doors that open
    // What shows once a door is open: the thickness of the door and the painted frame it closes against.
    void doorEdges() {
        const MatParams P(MAT_PAINT); const float eps = .005f;
        auto in_ = [&](float z, float y) { return std::min(doorP(z, y, 0.f).x, W * .5f - .05f); };
        for (int door = 0; door < 2; door++) {
            for (int rear = 0; rear < 2; rear++) {
                float edge = rear ? doorB : doorF, way = rear ? -1.f : 1.f; // way: out of the door
                float z = edge + way * (door ? -eps : eps);
                grid(out.paint, 1, 10, [&](float u, float v) {
                    float y = lerpf(doorLo + eps, topAt(edge) - s.edge, v); vec3 a = skin(atZ(z), y, -.006f).p;
                    return Pt{vec3(lerpf(in_(edge, y), a.x, u), y, z), vec3(0, 0, door ? way : -way)}; }, WHITE, P, 3, .8f);
            }
            float y = doorLo + (door ? eps : -eps);
            grid(out.paint, 1, 12, [&](float u, float v) {
                float z = lerpf(doorB + .01f, doorF - .01f, v); vec3 a = skin(atZ(z), y, -.006f).p;
                return Pt{vec3(lerpf(in_(z, y), a.x, u), y, z), vec3(0, door ? -1.f : 1.f, 0)}; }, WHITE, P, 3, .8f);
        }
        grid(out.trim, 12, 6, [&](float u, float v) { // the back of the lining, for the stretch in front of the armrest
            float z = lerpf(doorB + .02f, doorF - .02f, u), y = lerpf(doorLo + .02f, topAt(z) - .03f, v);
            return Pt{vec3(in_(z, y) + .012f, y, z), vec3(-1, 0, 0)}; }, rgb(0x3a3b3e), MatParams(MAT_DEFAULT, 0, 78, 0));
    }
    void splitDoors() {
        MeshBuilder* mesh[4] = {&out.paint, &out.trim, &out.cabin, &out.fine};
        float t0 = topAt(doorF) + .02f, t1 = topAt(doorB) + .02f, slope = (t0 - t1) / (doorF - doorB);
        for (int k = 0; k < 2; k++) {
            auto& o = out.door[k]; float sx = k ? -1.f : 1.f, hy = (doorLo + topAt(doorF)) * .5f;
            o.z0 = doorF; o.z1 = doorB; o.handleY = topAt(doorB + .14f) - .15f;
            o.hinge = vec3(sx * (skin(atZ(doorF), hy).p.x - .012f), hy, doorF);
            o.pane = 1 + (int)doorPane * 2 + k;
        }
        for (int m = 0; m < 4; m++) {
            MeshBuilder& b = *mesh[m];
            bool cabinMesh = m >= 2;
            float zm = (doorF + doorB) * .5f, X = cabinMesh ? doorP(std::min(zm, ringF - .3f), topAt(zm) - .1f, 0.f).x - .085f : W * .5f - .24f;
            float front = cabinMesh ? std::min(ringF - .30f, doorF) : doorF;
            std::vector<uint8_t> whole(b.verts.size(), 0); // 1 left mirror, 2 right: they ride on the door
            if (m < 2) for (auto& t : out.tags) if (t.part == CarPart::MirrorL && t.mesh == m) for (uint32_t i = t.v0; i < t.v1; i++) whole[i] = b.verts[i].pos[0] > 0 ? 1 : 2;
            if (m == 1) for (auto& t : rides) for (uint32_t i = t.first; i < t.second; i++) whole[i] = b.verts[i].pos[0] > 0 ? 1 : 2;
            std::vector<uint32_t> body, side[2], src; src.swap(b.idx);
            auto dist = [&](const Vertex& v, int plane, float sx) {
                switch (plane) {
                    case 0: return front - v.pos[2];
                    case 1: return v.pos[2] - doorB;
                    case 2: return v.pos[1] - doorLo;
                    case 3: return t1 + slope * (v.pos[2] - doorB) - v.pos[1];
                    default: return v.pos[0] * sx - X;
                }
            };
            auto emit = [&](const std::vector<Vertex>& p, std::vector<uint32_t>& to) {
                uint32_t base = (uint32_t)b.verts.size();
                for (auto& v : p) b.verts.push_back(v);
                for (uint32_t i = 1; i + 1 < p.size(); i++) { to.push_back(base); to.push_back(base + i); to.push_back(base + i + 1); }
            };
            for (size_t i = 0; i + 2 < src.size(); i += 3) {
                const uint32_t* q = &src[i];
                if (whole[q[0]]) { auto& to = side[whole[q[0]] - 1]; to.insert(to.end(), q, q + 3); continue; }
                float sx = b.verts[q[0]].pos[0] + b.verts[q[1]].pos[0] + b.verts[q[2]].pos[0] > 0 ? 1.f : -1.f;
                bool out_ = false, all = true;
                for (int pl = 0; pl < 5; pl++) {
                    int n = 0; for (int j = 0; j < 3; j++) n += dist(b.verts[q[j]], pl, sx) >= 0;
                    if (!n) out_ = true;
                    if (n < 3) all = false;
                }
                auto& mine = side[sx > 0 ? 0 : 1];
                if (out_) { body.insert(body.end(), q, q + 3); continue; }
                if (all) { mine.insert(mine.end(), q, q + 3); continue; }
                std::vector<Vertex> poly{b.verts[q[0]], b.verts[q[1]], b.verts[q[2]]};
                std::vector<std::vector<Vertex>> rest;
                for (int pl = 0; pl < 5 && poly.size() > 2; pl++) {
                    std::vector<Vertex> a, c;
                    for (size_t j = 0; j < poly.size(); j++) {
                        const Vertex &v = poly[j], &w = poly[(j + 1) % poly.size()];
                        float dv = dist(v, pl, sx), dw = dist(w, pl, sx);
                        (dv >= 0 ? a : c).push_back(v);
                        if ((dv >= 0) == (dw >= 0)) continue;
                        float f = dv / (dv - dw); Vertex x = v;
                        for (int e = 0; e < 3; e++) x.pos[e] = lerpf(v.pos[e], w.pos[e], f);
                        for (int e = 0; e < 3; e++) x.normal[e] = (int8_t)lerpf((float)v.normal[e], (float)w.normal[e], f);
                        for (int e = 0; e < 4; e++) x.color[e] = (uint8_t)lerpf((float)v.color[e], (float)w.color[e], f);
                        for (int e = 0; e < 2; e++) x.uv[e] = lerpf(v.uv[e], w.uv[e], f);
                        a.push_back(x); c.push_back(x);
                    }
                    if (c.size() > 2) rest.push_back(c);
                    poly.swap(a);
                }
                if (poly.size() < 3) { body.insert(body.end(), q, q + 3); continue; }
                emit(poly, mine);
                for (auto& r : rest) emit(r, body);
            }
            b.idx = body;
            for (int k = 0; k < 2; k++) {
                out.door[k].first[m] = (uint32_t)b.idx.size(); out.door[k].count[m] = (uint32_t)side[k].size();
                b.idx.insert(b.idx.end(), side[k].begin(), side[k].end());
            }
        }
    }

    float Y(float m) const { return ground + m; }   // metres above the road → body space
    bool is(const char* a) const { return form("facet") ? !strcmp(a, "suv") : d.style == a; } // flat from nose to tail: no open bed, whatever it is sold as
    bool form(const char* a) const { return d.body == a; }
    bool sedanLike() const { return is("sedan") || is("taxi") || is("police"); }

    static Shape shapeFor(const VehicleDef& d) {
        const std::string& k = d.style;
        float H = d.size.y;
        if (k == "sports") return {{{-1, .80f}, {-.90f, .875f}, {-.62f, .90f}, {-.25f, .835f}, {.1f, .80f}, {.38f, .80f}, {.70f, .71f}, {.90f, .60f}, {1, .50f}},
                                   .44f, .02f, -.30f, -.74f, H, .31f, .17f, .08f, .46f, .30f, .20f, .05f, .09f, .045f, .045f, {{1.07f, 1.53f}, {1.58f, 1.90f}}, .13f};
        if (k == "muscle") return {{{-1, .88f}, {-.92f, .955f}, {-.60f, .975f}, {-.25f, .93f}, {.1f, .915f}, {.32f, .93f}, {.70f, .90f}, {.92f, .84f}, {1, .76f}},
                                   .30f, .02f, -.32f, -.74f, H, .30f, .09f, .05f, .22f, .20f, .03f, .04f, .075f, .035f, .06f, {{1.07f, 1.48f}, {1.53f, 1.66f}}, .17f};
        if (k == "suv") return {{{-1, 1.08f}, {-.9f, 1.13f}, {-.3f, 1.12f}, {.2f, 1.10f}, {.42f, 1.09f}, {.78f, 1.02f}, {.94f, .95f}, {1, .84f}},
                                .43f, .20f, -.86f, -.965f, H - .05f, .22f, .10f, .05f, .24f, .18f, .05f, .02f, .05f, .05f, .09f, {{1.05f, 1.36f}, {1.40f, 1.68f}, {1.72f, 1.93f}}, .26f};
        if (k == "pickup") return {{{-1, 1.14f}, {-.9f, 1.15f}, {-.2f, 1.13f}, {.2f, 1.11f}, {.46f, 1.10f}, {.80f, 1.04f}, {.95f, .97f}, {1, .86f}},
                                   .47f, .26f, -.10f, -.165f, H, .22f, .08f, .03f, .20f, .10f, .04f, .01f, .05f, .05f, .10f, {{1.06f, 1.60f}, {1.65f, 1.90f}}, .27f};
        if (d.id == "swat") return {{{-1, 1.26f}, {0, 1.26f}, {.52f, 1.26f}, {.62f, 1.25f}, {.80f, 1.17f}, {.95f, 1.08f}, {1, .98f}},
                                    .66f, .50f, -.985f, -.992f, H - .08f, .10f, .05f, .02f, .14f, .07f, .03f, .0f, .02f, .02f, .10f, {{1.03f, 1.28f}}, .30f};
        if (k == "van") return {{{-1, 1.08f}, {0, 1.08f}, {.52f, 1.07f}, {.66f, 1.05f}, {.84f, .97f}, {.95f, .88f}, {1, .78f}},
                                .70f, .44f, -.975f, -.985f, H, .15f, .13f, .03f, .26f, .10f, .07f, .0f, .03f, .03f, .06f, {{1.04f, 1.36f}}, .21f};
        // sedan, taxi, police
        return {{{-1, .90f}, {-.92f, .985f}, {-.66f, 1.005f}, {-.3f, .955f}, {.1f, .925f}, {.40f, .925f}, {.72f, .855f}, {.92f, .76f}, {1, .66f}},
                .41f, .10f, -.36f, -.70f, H, .29f, .14f, .09f, .36f, .28f, .10f, .05f, .065f, .025f, .05f, {{1.07f, 1.46f}, {1.50f, 1.86f}}, .17f};
    }

    // ------------------------------------------------------------ the outline seen from above (left half, nose to tail)
    std::vector<vec2> line, lineN; std::vector<float> arc;
    void makeOutline() {
        float hw = W * 0.5f, hl = L * 0.5f;
        std::vector<vec2> p;
        for (int i = 0; i <= 16; i++) { float x = (hw - s.cornF) * i / 16.f; p.push_back({x, hl - s.bowF * (x / hw) * (x / hw)}); }
        float zf = p.back().y;
        for (int i = 1; i <= 16; i++) { float a = PI * 0.5f * i / 16; p.push_back({hw - s.cornF + s.cornF * std::sin(a), zf - s.cornF * 1.25f * (1 - std::cos(a))}); }
        float z1 = p.back().y, zr = -hl + s.bowR * std::pow((hw - s.cornR) / hw, 2.f), z0 = zr + s.cornR * 1.25f;
        for (int i = 1; i < 60; i++) p.push_back({hw, lerpf(z1, z0, i / 60.f)});
        for (int i = 0; i <= 16; i++) { float a = PI * 0.5f * i / 16; p.push_back({hw - s.cornR + s.cornR * std::cos(a), z0 - s.cornR * 1.25f * std::sin(a)}); }
        for (int i = 15; i >= 0; i--) { float x = (hw - s.cornR) * i / 16.f; p.push_back({x, -hl + s.bowR * (x / hw) * (x / hw)}); }
        // the flanks draw in gently toward both ends
        for (auto& q : p) q.x *= 1.f - 0.035f * std::pow(std::fabs(q.y) / hl, 3.f);
        for (int it = 0; it < 6; it++) { auto c = p; for (size_t i = 1; i + 1 < p.size(); i++) p[i] = c[i] * 0.5f + (c[i - 1] + c[i + 1]) * 0.25f; }
        line = p; arc.assign(p.size(), 0); lineN.resize(p.size());
        for (size_t i = 1; i < p.size(); i++) arc[i] = arc[i - 1] + glm::length(p[i] - p[i - 1]);
        for (size_t i = 0; i < p.size(); i++) {
            vec2 a = i ? p[i - 1] : vec2(-p[1].x, p[1].y), b = i + 1 < p.size() ? p[i + 1] : vec2(-p[i - 1].x, p[i - 1].y);
            vec2 t = glm::normalize(b - a); lineN[i] = {-t.y, t.x};
        }
    }
    float total() const { return arc.back(); }
    void along(float a, vec2& p, vec2& n) const {
        a = clampf(a, 0, total());
        size_t i = std::upper_bound(arc.begin(), arc.end(), a) - arc.begin();
        i = std::min(std::max<size_t>(i, 1), arc.size() - 1);
        float w = (a - arc[i - 1]) / std::max(arc[i] - arc[i - 1], 1e-6f);
        p = glm::mix(line[i - 1], line[i], w); n = glm::normalize(glm::mix(lineN[i - 1], lineN[i], w));
    }
    float atZ(float z) const { // arc position on the flank at this z
        for (size_t i = 1; i < line.size(); i++) if (line[i].y <= z) return lerpf(arc[i - 1], arc[i], (line[i - 1].y - z) / std::max(line[i - 1].y - line[i].y, 1e-6f));
        return total();
    }
    float topAt(float z) const { return Y(smoothTable(s.top, clampf(z / (L * 0.5f), -1, 1))); }

    vec3 skinP(float a, float y) const {
        vec2 o, n; along(a, o, n);
        float top = topAt(o.y) - s.edge, sill = Y(s.sill);
        float h = (y - sill) / std::max(top - sill, 0.05f);
        static const float SIDE[][2] = {{0, -.060f}, {.12f, -.030f}, {.40f, -.012f}, {.66f, 0.f}, {.74f, -.004f}, {1, -.030f}};
        static const float NOSE[][2] = {{0, -.090f}, {.10f, -.030f}, {.28f, 0.f}, {.50f, -.004f}, {.60f, -.022f}, {1, -.060f}};
        static const float TAIL[][2] = {{0, -.110f}, {.16f, -.020f}, {.34f, 0.f}, {.52f, -.004f}, {.60f, -.024f}, {1, -.045f}};
        float up = saturate((h - 0.55f) / 0.45f);
        float sd = table(SIDE, h) - s.waist * up * up * 0.6f;
        float kf = smoothstepf(0.10f, 0.75f, n.y), kr = smoothstepf(0.10f, 0.75f, -n.y);
        float off = sd * (1 - kf - kr) + table(NOSE, h) * kf + table(TAIL, h) * kr;
        float shift = up * up * (s.leanR * smoothstepf(0.f, 0.7f, -n.y) - s.leanF * smoothstepf(0.f, 0.7f, n.y)); // lean, along the car
        if (kf < 0.6f && kr < 0.6f)
            for (float zc : {d.wheelbase * 0.5f, -d.wheelbase * 0.5f}) {
                float r = glm::length(vec2(o.y - zc, y - Y(d.wheelRadius))), R = d.wheelRadius + s.archGap;
                float e = (r - R) / (r > R ? 0.15f : 0.06f);
                off += s.flare * std::exp(-e * e);
            }
        return {o.x + n.x * off, y, o.y + n.y * off + shift};
    }
    Pt skin(float a, float y, float lift = 0) const {
        const float e = 0.006f;
        // mirror across the centre line so the seam there is smooth
        auto P = [&](float q, float yy) { if (q < 0) { vec3 v = skinP(-q, yy); v.x = -v.x; return v; } if (q > total()) { vec3 v = skinP(2 * total() - q, yy); v.x = -v.x; return v; } return skinP(q, yy); };
        vec3 n = glm::normalize(glm::cross(P(a, y + e) - P(a, y - e), P(a - e, y) - P(a + e, y)));
        return {P(a, y) + n * lift, n};
    }

    // ------------------------------------------------------------ emitting
    // A grid of points, on the left (+x) and mirrored to the right. Winding follows the normals.
    template <class F> void grid(MeshBuilder& mb, int nu, int nv, F f, vec3 col, MatParams m, int sides = 3, float ao = 1.f) const {
        for (int sd = 0; sd < 2; sd++) {
            if (!(sides & (1 << sd))) continue;
            float sx = sd ? -1.f : 1.f;
            uint32_t base = (uint32_t)mb.verts.size();
            std::vector<Pt> g((nu + 1) * (nv + 1));
            for (int j = 0; j <= nv; j++)
                for (int i = 0; i <= nu; i++) {
                    Pt q = f(i / (float)nu, j / (float)nv);
                    q.p.x *= sx; q.n.x *= sx;
                    g[j * (nu + 1) + i] = q;
                    mb.vertex(q.p, q.n, col, {i / (float)nu * 2 - 1, j / (float)nv * 2 - 1}, m, ao);
                }
            for (int j = 0; j < nv; j++)
                for (int i = 0; i < nu; i++) {
                    uint32_t k = j * (nu + 1) + i, k1 = k + 1, k2 = k + nu + 2, k3 = k + nu + 1;
                    vec3 c = glm::cross(g[k2].p - g[k].p, g[k3].p - g[k1].p);
                    if (glm::dot(c, c) < 1e-14f) continue;
                    if (glm::dot(c, g[k].n + g[k1].n + g[k2].n + g[k3].n) > 0) mb.quad(base + k, base + k1, base + k2, base + k3);
                    else mb.quad(base + k, base + k3, base + k2, base + k1);
                }
        }
    }
    // Something laid on the skin: four corners as (arc, metres up). Arc is from the nose's centre; tail() counts from the tail.
    float tail(float a) const { return total() - a; }
    void lay(MeshBuilder& mb, vec2 bl, vec2 br, vec2 tr, vec2 tl, float lift, vec3 col, MatParams m, int sides = 3) const {
        if (lowDetail && lift < 0.004f) return;
        float w = std::max(std::fabs(br.x - bl.x), std::fabs(tr.x - tl.x)), h = std::max(std::fabs(tl.y - bl.y), std::fabs(tr.y - br.y));
        int nu = lowDetail ? 2 : std::max(1, std::min(24, (int)std::ceil(w / 0.05f))), nv = lowDetail ? 1 : std::max(1, std::min(10, (int)std::ceil(h / 0.05f)));
        grid(mb, nu, nv, [&](float u, float v) { vec2 q = glm::mix(glm::mix(bl, br, u), glm::mix(tl, tr, u), v); return skin(q.x, Y(q.y), lift); }, col, m, sides);
    }
    void band(MeshBuilder& mb, float a0, float a1, float y0, float y1, float lift, vec3 col, MatParams m, int sides = 3) const { lay(mb, {a0, y0}, {a1, y0}, {a1, y1}, {a0, y1}, lift, col, m, sides); }
    void seam(float a0, float y0, float a1, float y1, float w = 0.007f) const { // a panel gap
        if (lowDetail) return;
        vec2 q0(a0, y0), q1(a1, y1), t = glm::normalize(q1 - q0), n(-t.y * w * 0.5f, t.x * w * 0.5f);
        int nu = std::max(1, (int)(glm::length(q1 - q0) / 0.05f));
        grid(out.trim, nu, 1, [&](float u, float v) { vec2 q = glm::mix(q0, q1, u) + n * (v * 2 - 1); return skin(q.x, Y(q.y), 0.0032f); }, BLACK, MatParams());
    }
    // bonnet, boot: a point at k (0 centre .. 1 edge) of the row at arc a
    vec3 deckP(float a, float k) const {
        vec2 o, n; along(a, o, n);
        float y = topAt(o.y);
        vec3 e = skinP(a, y - s.edge); e -= vec3(n.x, 0, n.y) * s.edge;
        float crown = 0.045f * smoothstepf(0.f, 0.35f, std::min(L * 0.5f - o.y, o.y + L * 0.5f));
        return {e.x * k, y + crown * (1 - k * k), lerpf(e.z + (o.x > 0.01f ? 0.f : 0.f), e.z, k)};
    }
    void box(MeshBuilder& mb, vec3 c, vec3 h, vec3 col, MatParams m = MatParams(), int sides = 1) const {
        mb.addBox(c, h, col, m, 0, true);
        if (sides == 3) mb.addBox(vec3(-c.x, c.y, c.z), h, col, m, 0, true);
    }
    // rounded lump: mirrors, handles, cushions
    void pod(MeshBuilder& mb, vec3 c, vec3 r, vec3 col, MatParams m, float square = 0.5f, int sides = 3, const mat3& rot = mat3(1.f), int seg = 12) const {
        grid(mb, seg, seg / 2, [&](float u, float v) {
            float a = u * 2 * PI, b = (v - 0.5f) * PI;
            vec3 q(std::cos(b) * std::cos(a), std::sin(b), std::cos(b) * std::sin(a));
            auto sq = [&](float x) { return std::copysign(std::pow(std::fabs(x), square), x); };
            vec3 n(std::copysign(std::pow(std::fabs(q.x), 2 - square), q.x), std::copysign(std::pow(std::fabs(q.y), 2 - square), q.y), std::copysign(std::pow(std::fabs(q.z), 2 - square), q.z));
            return Pt{c + rot * (vec3(sq(q.x), sq(q.y), sq(q.z)) * r), glm::normalize(rot * (n / r) + vec3(1e-6f))};
        }, col, m, sides);
    }

    // ------------------------------------------------------------ lower body
    struct Row { float a; float low; };       // position along the outline and the height its skin starts at
    std::vector<Row> rows() const {
        std::vector<Row> r;
        float sill = Y(s.sill), cy = Y(d.wheelRadius), R = d.wheelRadius + s.archGap;
        float corner = atZ(L * 0.5f - s.bowF - s.cornF * 1.3f), cornerR = atZ(-L * 0.5f + s.bowR + s.cornR * 1.3f);
        auto span = [&](float a0, float a1, float step) { int n = std::max(1, (int)std::ceil((a1 - a0) / step)); for (int i = 0; i < n; i++) r.push_back({lerpf(a0, a1, i / (float)n), sill}); };
        float f = lowDetail ? 2.6f : 1.f;
        span(0, corner, 0.06f * f);
        float prev = corner;
        for (float zc : {d.wheelbase * 0.5f, -d.wheelbase * 0.5f}) {
            float a0 = atZ(zc + R), a1 = atZ(zc - R);
            span(prev, a0, 0.10f * f);
            r.push_back({a0, sill});
            int n = lowDetail ? 8 : 20;
            for (int i = 0; i <= n; i++) { float t = PI * i / n; r.push_back({atZ(zc + R * std::cos(t)), cy + R * std::sin(t)}); }
            r.push_back({a1, sill});
            prev = a1;
        }
        span(prev, cornerR, 0.10f * f); span(cornerR, total(), 0.06f * f);
        r.push_back({total(), sill});
        return r;
    }
    void body() {
        auto rs = rows();
        const MatParams P(MAT_PAINT);
        int nv = lowDetail ? 4 : 13;
        // flank
        for (float sx : {1.f, -1.f}) {
            uint32_t base = (uint32_t)out.paint.verts.size();
            for (auto& r : rs) {
                vec2 o, n; along(r.a, o, n);
                float top = topAt(o.y) - s.edge;
                for (int j = 0; j <= nv; j++) {
                    float v = j / (float)nv, y = lerpf(r.low, top, v);
                    Pt q = skin(r.a, y);
                    q.p.x *= sx; q.n.x *= sx;
                    out.paint.vertex(q.p, q.n, WHITE, {0, 0}, P, lerpf(0.62f, 1.f, saturate((y - Y(s.sill)) / 0.45f)));
                }
            }
            for (size_t i = 0; i + 1 < rs.size(); i++)
                for (int j = 0; j < nv; j++) {
                    uint32_t a = base + (uint32_t)i * (nv + 1) + j, b = a + nv + 1;
                    if (sx < 0) out.paint.quad(a, a + 1, b + 1, b); else out.paint.quad(a, b, b + 1, a + 1);
                }
        }
        // rounded shoulder, then the bonnet and boot (nothing under the glasshouse or over a pickup's bed)
        int ne = lowDetail ? 2 : 4, nk = lowDetail ? 3 : 8;
        float bed0 = is("pickup") ? -L * 0.5f + 0.10f : 1e9f, bed1 = ringR - 0.06f;
        std::vector<float> as;
        for (auto& r : rs) if (as.empty() || r.a > as.back() + 1e-4f) as.push_back(r.a);
        for (float z : {ringF, ringR, bed0, bed1}) if (std::fabs(z) < L * 0.5f) as.push_back(atZ(z));
        std::sort(as.begin(), as.end());
        for (size_t i = 0; i + 1 < as.size(); i++) {
            float a0 = as[i], a1 = as[i + 1];
            if (a1 - a0 < 1e-4f) continue;
            vec2 o, n; along((a0 + a1) * 0.5f, o, n);
            grid(out.paint, 1, ne, [&](float u, float v) {
                float a = lerpf(a0, a1, u), t = v * PI * 0.5f;
                vec2 oo, nn; along(a, oo, nn);
                float y = topAt(oo.y);
                vec3 e = skinP(a, y - s.edge), nv3 = skin(a, y - s.edge - 0.01f).n;
                vec3 p = e + vec3(nn.x, 0, nn.y) * (s.edge * (std::cos(t) - 1)) + vec3(0, s.edge * std::sin(t), 0);
                return Pt{p, glm::normalize(nv3 * std::cos(t) + deckN(a, 1.f) * std::sin(t))};
            }, WHITE, P);
            bool cabin = o.y < ringF && o.y > ringR, bed = o.y > bed0 && o.y < bed1;
            float kin = 0;
            if (cabin) kin = glassEdge(o.y);
            if (bed) kin = 1.f - s.shelf / (W * 0.5f);
            grid(out.paint, 1, cabin || bed ? 2 : nk, [&](float u, float v) {
                float a = lerpf(a0, a1, u), k = lerpf(1.f, kin, v);
                return Pt{deckP(a, k), deckN(a, k)};
            }, WHITE, P);
        }
    }
    vec3 deckN(float a, float k) const {
        const float e = 0.02f;
        float a0 = clampf(a - e, 0, total()), a1 = clampf(a + e, 0, total()), k0 = clampf(k - .03f, 0, 1), k1 = clampf(k + .03f, 0, 1);
        vec3 n = glm::cross(deckP(a0, k) - deckP(a1, k), deckP(a, k1) - deckP(a, k0));
        if (glm::length(n) < 1e-9f) return vec3(0, 1, 0);
        n = glm::normalize(n); return n.y < 0 ? -n : n;
    }
    float glassEdge(float z) const { // where the glasshouse meets the waistline, as a share of the half width
        (void)z; return 1.f - s.shelf / (W * 0.5f);
    }
    // liner: the curved roof of each wheel well and the wall behind the wheel
    void arches() {
        float cy = Y(d.wheelRadius), R = d.wheelRadius + s.archGap, inX = d.track * 0.5f - d.wheelWidth * 0.5f - 0.07f;
        int n = lowDetail ? 8 : 20;
        for (float zc : {d.wheelbase * 0.5f, -d.wheelbase * 0.5f}) {
            grid(out.trim, n, 1, [&](float u, float v) {
                float t = PI * u; vec3 e = skinP(atZ(zc + R * std::cos(t)), cy + R * std::sin(t));
                return Pt{vec3(lerpf(e.x - 0.001f, inX, v), e.y, zc + R * std::cos(t)), vec3(0, -std::sin(t), -std::cos(t))};
            }, BLACK, MatParams(), 3, 0.5f);
            grid(out.trim, n, 1, [&](float u, float v) {
                float t = PI * u;
                return Pt{vec3(inX, lerpf(Y(s.sill) - 0.05f, cy + R * std::sin(t), v), zc + R * std::cos(t)), vec3(1, 0, 0)};
            }, BLACK, MatParams(), 3, 0.4f);
            if (!lowDetail) // rolled edge
                grid(out.paint, n, 1, [&](float u, float v) {
                    float t = PI * u, r = R - 0.012f * v; Pt e = skin(atZ(zc + R * std::cos(t)), cy + R * std::sin(t));
                    return Pt{vec3(e.p.x - 0.010f * v * v + 0.001f, cy + r * std::sin(t), zc + r * std::cos(t)), glm::normalize(e.n + vec3(0, -std::sin(t), -std::cos(t)) * v)};
                }, WHITE, MatParams(MAT_PAINT));
        }
    }
    void underside() {
        float y = Y(s.sill), inX = d.track * 0.5f - d.wheelWidth * 0.5f - 0.07f;
        auto rs = rows();
        for (size_t i = 0; i + 1 < rs.size(); i++) {
            if (rs[i + 1].a - rs[i].a < 1e-4f) continue;
            bool arch = rs[i].low > y + 1e-3f || rs[i + 1].low > y + 1e-3f;
            grid(out.trim, 1, 1, [&](float u, float v) { vec3 e = skinP(u < 0.5f ? rs[i].a : rs[i + 1].a, y); return Pt{vec3(v * (arch ? std::min(inX, e.x) : e.x), y, e.z), vec3(0, -1, 0)}; }, RUBBER, MatParams(), 3, 0.5f);
        }
        if (lowDetail) return;
        // what hangs below: floor tunnel, axles, tank, exhaust
        float pan = Y(std::max(0.13f, d.clearance * 0.45f)), axF = d.wheelbase * 0.5f, axR = -axF, rW = d.wheelRadius;
        vec3 metal = rgb(0x3a3d42);
        if (y - pan > 0.02f) box(out.trim, vec3(0, (pan + y) * 0.5f, 0), vec3(inX * 0.9f, (y - pan) * 0.5f, L * 0.36f), RUBBER);
        for (float az : {axF, axR}) {
            box(out.trim, vec3(0, Y(rW), az), vec3(d.track * 0.5f - d.wheelWidth * 0.4f, 0.04f, 0.045f), metal, MatParams(MAT_PAINT));
            box(out.trim, vec3(0, Y(rW), az), vec3(0.15f, 0.11f, 0.14f), metal, MatParams(MAT_PAINT));
        }
        if (d.ev) { box(out.trim, vec3(0, pan + .02f, 0), vec3(inX * .95f, .05f, d.wheelbase * .5f - rW - .12f), rgb(0x24272b), MatParams(MAT_PAINT)); return; } // nothing but the battery
        float ex = -W * 0.26f;
        out.trim.addTube(vec3(ex, pan, axF * 0.5f), vec3(ex, pan, -L * 0.5f + 0.25f), 0.03f, 0.03f, 8, metal, MatParams(MAT_PAINT));
        out.trim.addTube(vec3(ex, pan + 0.02f, axR - rW), vec3(ex, pan + 0.02f, axR - rW - 0.35f), 0.09f, 0.09f, 10, metal, MatParams(MAT_PAINT));
    }

    // ------------------------------------------------------------ glasshouse
    static constexpr int RN = 96;
    vec3 belt[RN + 1], roofR[RN + 1];         // rings from the windscreen's centre, down the left side, to the rear window's centre (q 0..3)
    void makeGlasshouse() {
        auto ring = [&](vec3* o, float zf, float zr, bool top) {
            float bow = top ? 0.07f : (d.id == "swat" ? 0.03f : 0.15f), bowR = top ? 0.03f : 0.05f;
            for (int i = 0; i <= RN; i++) {
                float q = 3.f * i / RN;
                auto sideX = [&](float z) { return top ? W * 0.5f - s.roofIn : std::max(0.2f, deckP(atZ(z), 1.f).x - s.shelf * 0.55f); };
                float x, z;
                if (q < 1) { x = q * sideX(zf); z = zf + bow * (1 - q * q); }
                else if (q <= 2) {
                    z = lerpf(zf, zr, q - 1);
                    if (top) z = lerpf(z, clampf(lerpf(ringF, ringR, q - 1), zr, zf), s.upright * smoothstepf(0.f, 0.15f, q - 1) * smoothstepf(1.f, 0.85f, q - 1));
                    x = sideX(z); if (top) x -= 0.03f * std::pow(std::fabs(q - 1.5f) * 2, 3.f); }
                else { float k = 3 - q; x = k * sideX(zr); z = zr - bowR * (1 - k * k); }
                float y;
                if (top) y = Y(s.roof) - 0.060f - 0.03f * std::pow(std::fabs((z - (zf + zr) * 0.5f) / ((zf - zr) * 0.5f)), 2.f);
                else y = topAt(clampf(z, -L * 0.5f, L * 0.5f)) - 0.012f + (x < 0.6f * sideX(z) ? 0.02f : 0.f) * 0.f;
                o[i] = {x, y, z};
            }
            for (int it = 0; it < 3; it++) { std::vector<vec3> c(o, o + RN + 1); for (int i = 1; i < RN; i++) o[i] = c[i] * 0.5f + (c[i - 1] + c[i + 1]) * 0.25f; }
        };
        ring(belt, ringF, ringR, false);
        ring(roofR, s.za1 * L * 0.5f, s.zc1 * L * 0.5f, true);
    }
    vec3 houseP(float q, float g) const {
        float m = 1; if (q < 0) { q = -q; m = -1; } if (q > 3) { q = 6 - q; m = -1; }
        float f = q / 3 * RN; int i = std::min((int)f, RN - 1); f -= i;
        vec3 a = glm::mix(belt[i], belt[i + 1], f), b = glm::mix(roofR[i], roofR[i + 1], f), p = glm::mix(a, b, g);
        vec3 t = belt[i + 1] - belt[i]; vec3 nrm = glm::normalize(vec3(-t.z, 0, t.x) + vec3(1e-5f, 0, 0));
        p += nrm * (0.028f * 4 * g * (1 - g));     // panes bulge a little
        p.x *= m; return p;
    }
    Pt house(float q, float g, float lift = 0) const {
        const float e = 0.02f; float g0 = std::max(0.f, g - .03f), g1 = std::min(1.f, g + .03f);
        vec3 n = glm::normalize(glm::cross(houseP(q, g1) - houseP(q, g0), houseP(q - e, g) - houseP(q + e, g)));
        return {houseP(q, g) + n * lift, n};
    }
    void frame(float q0, float q1, float g0, float g1, vec3 col, MatParams m, bool paint, float lift = 0) {
        int nu = lowDetail ? std::max(1, (int)((q1 - q0) * 5)) : std::max(2, (int)((q1 - q0) * 22)), nv = g1 - g0 > 0.3f && !lowDetail ? 5 : 1;
        grid(paint ? out.paint : out.trim, nu, nv, [&](float u, float v) { return house(lerpf(q0, q1, u), lerpf(g0, g1, v), lift); }, col, m);
        if (!lowDetail) grid(out.trim, nu, nv, [&](float u, float v) { Pt p = house(lerpf(q0, q1, u), lerpf(g0, g1, v), -0.028f); p.n = -p.n; return p; }, headlining() * 0.72f, MatParams(MAT_DEFAULT, 0, 78, 1), 3, 0.8f);
    }
    template <class F> void tagged(CarPart part, bool sided, F f) {
        uint32_t p = (uint32_t)out.paint.verts.size(), t = (uint32_t)out.trim.verts.size();
        f();
        if (out.paint.verts.size() > p) out.tags.push_back({part, 0, p, (uint32_t)out.paint.verts.size(), sided});
        if (out.trim.verts.size() > t) out.tags.push_back({part, 1, t, (uint32_t)out.trim.verts.size(), sided});
    }
    void pane(float q0, float q1, float g0, float g1, float tint) {
        int nu = lowDetail ? 3 : std::max(3, (int)((q1 - q0) * 18)), nv = lowDetail ? 1 : 5;
        MatParams m(lowDetail ? MAT_GLASS : MAT_WINDOW);
        uint32_t v0 = (uint32_t)out.glass.verts.size(), i0 = (uint32_t)out.glass.idx.size();
        grid(lowDetail ? out.trim : out.glass, nu, nv, [&](float u, float v) { return house(lerpf(q0, q1, u), lerpf(g0, g1, v), -0.010f); }, lowDetail ? rgb(0x1a2430) : rgb(0x2c3a40), m, 3, lowDetail ? 1.f : tint);
        if (lowDetail) return;
        uint32_t v1 = (uint32_t)out.glass.verts.size(), i1 = (uint32_t)out.glass.idx.size(), vm = (v0 + v1) / 2, im = (i0 + i1) / 2;
        auto note = [&](uint32_t a, uint32_t b, uint32_t c, uint32_t e, bool screen) {
            CarMeshes::Pane p{a, b, c, e, vec3(0), vec3(1e9f), vec3(-1e9f), screen};
            for (uint32_t i = a; i < b; i++) { const float* q = out.glass.verts[i].pos; vec3 x(q[0], q[1], q[2]); p.lo = glm::min(p.lo, x); p.hi = glm::max(p.hi, x); }
            p.center = (p.lo + p.hi) * 0.5f;
            out.panes.push_back(p);
        };
        if (q0 < 0.01f || q1 > 2.99f) note(v0, v1, i0, i1, q0 < 0.01f); // front and rear windows are one sheet
        else { note(v0, vm, i0, im, false); note(vm, v1, im, i1, false); }
        // black border baked onto the glass
        float bu = 0.022f, bv = 0.045f;
        const uint32_t e0 = (uint32_t)out.trim.verts.size();
        auto edge = [&](float a0, float a1, float b0, float b1) { grid(out.trim, std::max(1, (int)((a1 - a0) * 14)), 1, [&](float u, float v) { return house(lerpf(a0, a1, u), lerpf(b0, b1, v), -0.004f); }, BLACK, MatParams(MAT_PAINT)); };
        edge(q0, q1, g0, g0 + bv * 0.7f); edge(q0, q1, g1 - bv * 0.7f, g1); 
        if (q0 > 0.01f) edge(q0, q0 + bu, g0, g1);
        if (q1 < 2.99f) edge(q1 - bu, q1, g0, g1);
        if (q0 != s.panes[doorPane].x) return;
        if (framedGlass()) { // the frame round the window of a door, seen when it stands open
            const int N = 10; std::vector<vec3> ring;
            for (int i = 0; i <= N; i++) ring.push_back(houseP(q0 + .006f, lerpf(g0, g1 - .012f, (float)i / N)));
            for (int i = 1; i <= N; i++) ring.push_back(houseP(lerpf(q0 + .006f, q1 - .004f, (float)i / N), g1 - .012f));
            for (int i = 1; i <= N; i++) ring.push_back(houseP(q1 - .004f, lerpf(g1 - .012f, g0, (float)i / N)));
            for (float m : {1.f, -1.f}) for (size_t i = 0; i + 1 < ring.size(); i++) { const vec3 M(m, 1, 1), in(.016f, 0, 0); out.trim.addTube((ring[i] - in) * M, (ring[i + 1] - in) * M, .013f, .013f, 6, rgb(0x17181a), GLOSS); }
        }
        rides.push_back({e0, (uint32_t)out.trim.verts.size()});
    }
    std::vector<std::pair<uint32_t, uint32_t>> rides; // stretches of the trim that belong to the front doors whole, though they are above the waist
    // The cloth of the roof lining and, a little darker, of the pillars.
    vec3 headlining() const {
        if (is("police")) return rgb(0x3e4044);
        if (is("sports") || is("muscle")) return rgb(0x48474a);
        if (is("taxi") || is("van") || is("pickup")) return rgb(0x6c6a66);
        return rgb(0x8a857c);
    }
    void glasshouse() {
        const MatParams P(MAT_PAINT);
        const float lo = 0.03f, hi = 0.94f;
        bool cargo = is("van");
        float a = 0.90f, c0 = s.panes.back().y, c1 = is("pickup") ? 2.16f : is("suv") ? 2.12f : 2.14f;
        if (cargo) c1 = 2.10f;
        pane(0, a, lo, hi, d.id == "swat" ? 0.55f : 0.30f);
        for (auto& w : s.panes) pane(w.x, w.y, lo, hi, d.id == "swat" ? 0.62f : size_t(&w - s.panes.data()) <= doorPane ? 0.38f : 0.50f);
        frame(0, 3, hi, 1.f, WHITE, P, true);
        frame(0, 3, -0.02f, lo, BLACK, P, false);
        frame(a, s.panes[0].x, lo, hi, WHITE, P, true);
        for (size_t i = 0; i + 1 < s.panes.size(); i++) {
            if (i != doorPane || lowDetail) { frame(s.panes[i].y, s.panes[i + 1].x, lo, hi, BLACK, P, false); continue; }
            const uint32_t v0 = (uint32_t)out.trim.verts.size(); // the front half of this pillar is the door's own frame
            frame(s.panes[i].y, doorQ - .002f, lo, hi, BLACK, P, false); rides.push_back({v0, (uint32_t)out.trim.verts.size()});
            frame(doorQ - .002f, doorQ + .002f, lo, hi, rgb(0x040404), MatParams(), false, -.004f);
            frame(doorQ + .002f, s.panes[i + 1].x, lo, hi, BLACK, P, false);
        }
        frame(c0, c1, lo, hi, WHITE, P, true);
        if (cargo) { // rear doors with small windows
            frame(c1, 3, lo, 0.28f, WHITE, P, true); frame(c1, 2.28f, 0.28f, 0.80f, WHITE, P, true); frame(2.86f, 3, 0.28f, 0.80f, WHITE, P, true); frame(c1, 3, 0.80f, hi, WHITE, P, true);
            pane(2.28f, 2.86f, 0.28f, 0.80f, 0.55f);
        } else pane(c1, 3, lo, hi, 0.45f);
        // roof: from the ring up over a crown
        int n = lowDetail ? 14 : 44, nk = lowDetail ? 3 : 8;
        auto roof = [&](float q, float k) {
            vec3 e = houseP(q, 1.f);
            float t = 1 - k, r = std::sin(std::min(1.f, t / 0.16f) * PI * 0.5f); // tight at the edge, nearly flat across
            float ends = std::min(1.f, std::min(std::fabs(e.z - s.za1 * L * 0.5f - 0.07f), std::fabs(e.z - s.zc1 * L * 0.5f + 0.03f)) / 0.16f);
            float cr = 0.030f * r * std::sin(ends * PI * 0.5f) + 0.030f * (1 - k * k) * ends;
            return vec3(e.x * k, e.y + cr, e.z);
        };
        grid(out.paint, n, nk, [&](float u, float v) {
            float q = u * 3, e = 0.03f, k = 1 - v;
            float q0 = std::max(0.001f, q - e), q1 = std::min(2.999f, q + e), k0 = std::max(0.f, k - .03f), k1 = std::min(1.f, k + .03f);
            vec3 nn = glm::cross(roof(q0, k) - roof(q1, k), roof(q, k1) - roof(q, k0));
            nn = glm::length(nn) > 1e-8f ? glm::normalize(nn) : vec3(0, 1, 0); if (nn.y < 0) nn = -nn;
            return Pt{roof(q, k), nn};
        }, WHITE, P);
        if (!lowDetail) grid(out.trim, 24, 2, [&](float u, float v) { vec3 e = houseP(u * 3, 0.97f); return Pt{vec3(e.x * (1 - v), e.y - 0.004f, e.z), vec3(0, -1, 0)}; }, headlining(), MatParams(MAT_DEFAULT, 0, 78, 1), 3, 0.85f);
    }

    // ------------------------------------------------------------ cabin
    void cabin() {
        MeshBuilder& t = out.cabin;
        float floor = Y(s.sill) + 0.05f, roofY = Y(s.roof);
        vec3 cloth = is("sports") ? rgb(0x6a2420) : is("muscle") ? rgb(0x2a2422) : is("taxi") ? rgb(0x33302c) : sedanLike() && !is("police") ? rgb(0x5a5248) : rgb(0x2c2e32);
        // tub: the insides of the doors and the floor
        grid(t, 40, 2, [&](float u, float v) { vec3 e = houseP(u * 3, 0.03f); vec3 c(e.x > 0.03f ? e.x - 0.025f : e.x, lerpf(e.y + 0.012f, floor, v), e.z); return Pt{c, glm::normalize(vec3(-e.x, 0.15f, (ringF + ringR) * 0.5f - e.z))}; }, DARK, MatParams(), 3, 0.7f);
        grid(t, 40, 1, [&](float u, float v) { vec3 e = houseP(u * 3, 0.f); return Pt{vec3(e.x * (1 - v), floor, e.z), vec3(0, 1, 0)}; }, rgb(0x1a1b1d), MatParams(), 3, 0.5f);
        // seats: hips as low as the roof makes them sit
        float hip = std::min(floor + (is("sports") ? 0.16f : 0.30f), roofY - (is("sports") ? 0.86f : 0.93f));
        float zs = lerpf(s.za1, s.zc1, is("van") ? 0.10f : is("suv") ? 0.22f : is("pickup") ? 0.26f : 0.36f) * L * 0.5f;
        if (is("van")) zs = s.za1 * L * 0.5f - 0.35f;
        // high enough to see over the dash, and far enough back for the wheel to clear it
        float dz = dashZ(), dy = topAt(ringF) - 0.03f;
        hip = std::max(hip, std::min(dy - 0.40f, roofY - 0.93f));
        zs = std::min(std::max(zs, doorB + (is("sports") || is("muscle") ? 0.30f : 0.22f)), std::min(dz - 0.24f - 0.50f, doorF - 0.22f)); // beside the door, ahead of its pillar
        if (form("dart") || form("arch")) zs = std::min(zs, s.za1 * L * .5f - .20f); // his head under the roof, not in the slope of the screen
        float sx = W * 0.5f - (is("sports") ? 0.56f : 0.54f);
        seatPos = vec3(sx, hip, zs);
        auto seatAt = [&](vec3 h, float wide, int sides) {
            mat3 lean = glm::mat3_cast(glm::angleAxis(-0.30f, vec3(1, 0, 0)));
            pod(t, h + vec3(0, -0.13f, 0.10f), vec3(wide, 0.085f, 0.27f), cloth, MatParams(MAT_DEFAULT, 1, 77), 0.35f, sides);
            pod(t, h + vec3(0, 0.20f, -0.20f), vec3(wide * 0.96f, 0.34f, 0.075f), cloth, MatParams(MAT_DEFAULT, 1, 77), 0.35f, sides, lean);
            pod(t, h + vec3(0, 0.60f, -0.33f), vec3(std::min(wide * 0.55f, 0.13f), 0.085f, 0.045f), cloth, MatParams(MAT_DEFAULT, 1, 77), 0.4f, sides, lean);
        };
        seatAt(seatPos, 0.235f, 3);
        if (sedanLike() || is("suv")) seatAt(vec3(0.0f, hip, zs - (is("suv") ? 0.95f : 0.86f)), W * 0.5f - 0.24f, 1);
        // dashboard, steering wheel, console, mirror
        pod(t, vec3(0, dy - 0.10f, dz), vec3(W * 0.5f - 0.13f, 0.115f, 0.24f), rgb(0x42454a), MatParams(), 0.4f, 1, mat3(1.f), 16);
        box(t, vec3(0, floor + 0.12f, zs + 0.05f), vec3(0.09f, 0.12f, 0.42f), rgb(0x3a3c40));
        vec3 wc = wheelCentre();
        mat3 tilt = glm::mat3_cast(glm::angleAxis(-1.12f, vec3(1, 0, 0)));
        const int N = 22;
        grid(t, N, 6, [&](float u, float v) {
            float a = u * 2 * PI, b = v * 2 * PI; vec3 c(std::cos(a), 0, std::sin(a));
            vec3 nn = c * std::cos(b) + vec3(0, std::sin(b), 0);
            return Pt{wc + tilt * (c * 0.178f + nn * 0.014f), tilt * nn};
        }, BLACK, MatParams(), 1);
        for (float an : {0.f, PI, PI * 0.5f}) t.addTube(wc, wc + tilt * vec3(std::cos(an) * 0.17f, 0, -std::sin(an) * 0.17f), 0.02f, 0.012f, 6, rgb(0x33363a), MatParams());
        pod(t, wc, vec3(0.055f, 0.055f, 0.03f), rgb(0x33363a), MatParams(), 0.6f, 1);
        t.addTube(wc, vec3(wc.x, dy - 0.10f, dz - 0.1f), 0.025f, 0.03f, 6, BLACK, MatParams());
        // instruments: two dials under a hood
        vec3 gn = glm::normalize(vec3(0, 0.45f, -1.f)), gu = glm::normalize(vec3(0, 1.f, 0.45f)), g(wc.x, dy + 0.020f, dz - 0.20f);
        box(t, g + vec3(0, 0, 0.055f), vec3(0.135f, 0.050f, 0.045f), rgb(0x1c1e21));
        pod(t, g + vec3(0, 0.060f, 0.020f), vec3(0.150f, 0.012f, 0.075f), rgb(0x1c1e21), MatParams(), 0.3f, 1);
        auto dial = [&](float cx, float needle) {
            auto at = [&](float x, float y, float up) { return g + gn * (0.030f + up) + vec3(cx - x, 0, 0) + gu * y; }; // x to the driver's right
            auto part = [&](float r0, float r1, float a0, float a1, float up, vec3 c, MatParams m) { // angles clockwise from straight up
                int n = std::max(1, (int)((a1 - a0) / 0.26f));
                for (int i = 0; i < n; i++) {
                    float p = lerpf(a0, a1, (float)i / n), q = lerpf(a0, a1, (float)(i + 1) / n);
                    auto P = [&](float r, float an) { return at(std::sin(an) * r, std::cos(an) * r, up); };
                    { vec3 qa = P(r0, q), qb = P(r0, p), qc = P(r1, p), qd = P(r1, q); if (glm::dot(glm::cross(qc - qa, qd - qb), gn) > 0) t.addQuad(qa, qb, qc, qd, c, m); else t.addQuad(qa, qd, qc, qb, c, m); }
                }
            };
            part(0.0005f, 0.050f, 0, 2 * PI, 0.f, rgb(0x0c0d0f), MatParams());
            part(0.050f, 0.056f, 0, 2 * PI, 0.001f, rgb(0x9aa0a6), MatParams());
            for (int i = 0; i <= 8; i++) { float an = -2.2f + i * 0.55f; part(0.038f, 0.046f, an - 0.035f, an + 0.035f, 0.002f, rgb(0xd8e4ea), MatParams(MAT_EMISSIVE, 1)); }
            part(0.004f, 0.040f, needle - 0.05f, needle + 0.05f, 0.003f, rgb(0xe03018), MatParams(MAT_EMISSIVE, 1));
        };
        dial(0.062f, -1.75f); dial(-0.062f, -2.2f);
        vec3 mr = houseP(0, 0.86f); pod(t, vec3(0, mr.y, mr.z - 0.10f), vec3(0.11f, 0.032f, 0.016f), BLACK, MatParams(MAT_PAINT), 0.5f, 1);
        fineCabin();
    }
    float dashZ() const { const float far_ = ringF - 0.12f; if (static const bool tell = getenv("BK_DASH"); tell) printf("dash %s %.2f\n", d.id.c_str(), far_ - seatPos.z); return std::min(far_, seatPos.z + 1.06f); } // where the windscreen reaches far forward, the dashboard does not go with it
    vec3 wheelCentre() const { return seatPos + vec3(0, 0.30f, 0.44f); }
#include "game/car_cabin.inl"
#include "game/car_faces.inl"

    // ------------------------------------------------------------ lamps
    MatParams HEAD{MAT_EMISSIVE, 4}, TAIL{MAT_EMISSIVE, 3}, REV{MAT_EMISSIVE, 5}, TURN{MAT_EMISSIVE, 6}, CHROMED{MAT_PAINT, 0, 0, 3}, GLOSS{MAT_PAINT};
    // A headlamp: dark housing, bright lens elements inside, an amber turn signal at the outer end.
    void lamp(vec2 bl, vec2 br, vec2 tr, vec2 tl, int lenses, bool strip) {
        if (lowDetail) { lay(out.trim, bl, br, tr, tl, 0.006f, rgb(0xfff4e0), HEAD); return; }
        lay(out.trim, bl, br, tr, tl, 0.0045f, rgb(0x2a2d31), GLOSS);
        auto at = [&](float u, float v) { return glm::mix(glm::mix(bl, br, u), glm::mix(tl, tr, u), v); };
        for (int i = 0; i < lenses; i++) {
            float w = 0.66f / lenses, u0 = 0.05f + i * (w + 0.03f);
            lay(out.trim, at(u0, .20f), at(u0 + w, .20f), at(u0 + w, .84f), at(u0, .84f), 0.0075f, rgb(0xfff4e0), HEAD);
            lay(out.trim, at(u0 + w * .28f, .38f), at(u0 + w * .72f, .38f), at(u0 + w * .72f, .68f), at(u0 + w * .28f, .68f), 0.0095f, rgb(0x90989e), CHROMED);
        }
        if (strip) lay(out.trim, at(.03f, .02f), at(.97f, .02f), at(.97f, .13f), at(.03f, .13f), 0.0085f, rgb(0xf4f8ff), HEAD);
        lay(out.trim, at(.80f, .20f), at(.96f, .20f), at(.96f, .84f), at(.80f, .84f), 0.0075f, rgb(0xff9018), TURN);
    }
    void roundLamp(float a, float y, float r) {
        auto disc = [&](float rr, float lift, vec3 c, MatParams m) { grid(out.trim, lowDetail ? 8 : 20, 1, [&](float u, float v) { float t = u * 2 * PI; return skin(a + std::cos(t) * rr * v, Y(y + std::sin(t) * rr * v), lift); }, c, m); };
        if (!lowDetail) { disc(r * 1.16f, 0.006f, CHROME, CHROMED); disc(r * .35f, 0.016f, rgb(0x90989e), CHROMED); }
        disc(r, 0.012f, rgb(0xfff4e0), HEAD);
    }
    void tailLamp(vec2 bl, vec2 br, vec2 tr, vec2 tl, float amber, float white) { // arcs count from the tail's centre
        auto T = [&](vec2 v) { return vec2(tail(v.x), v.y); };
        auto at = [&](float u, float v) { return T(glm::mix(glm::mix(bl, br, u), glm::mix(tl, tr, u), v)); };
        if (lowDetail) { lay(out.trim, at(0, 0), at(1, 0), at(1, 1), at(0, 1), 0.006f, rgb(0xc01008), TAIL); return; }
        lay(out.trim, at(0, 0), at(1, 0), at(1, 1), at(0, 1), 0.0045f, rgb(0x380a0a), GLOSS);
        auto part = [&](float u0, float u1, vec3 c, MatParams m, float v0 = .10f, float v1 = .90f) { if (u1 - u0 > .01f) lay(out.trim, at(u0, v0), at(u1, v0), at(u1, v1), at(u0, v1), 0.0075f, c, m); };
        part(.02f, white - .01f, rgb(0xf0f0ec), REV, .10f, .90f);
        part(white + .01f, 1 - amber - .01f, rgb(0xc01008), TAIL);
        part(1 - amber + .01f, .98f, rgb(0xff6a10), TURN);
    }
    void lamps() {
        const float c = W * 0.5f; // the corner is about half the width along from the centre
        const bool df = faceLamps(), dt = tailLamps();
        if (df && dt) {
        } else if (is("sports")) {
            lamp({c - .42f, .545f}, {c + .22f, .600f}, {c + .30f, .665f}, {c - .36f, .600f}, 2, true);
            tailLamp({c - .52f, .70f}, {c + .10f, .69f}, {c + .10f, .765f}, {c - .52f, .755f}, .22f, .10f);
            band(out.trim, tail(c - .52f), total(), .724f, .738f, 0.0095f, rgb(0xc01008), TAIL);
        } else if (is("muscle")) {
            for (float x : {c - .22f, c - .44f}) roundLamp(x, .64f, .083f);
            for (int i = 0; i < 3; i++) tailLamp({c - .52f + i * .20f, .68f}, {c - .36f + i * .20f, .68f}, {c - .36f + i * .20f, .81f}, {c - .52f + i * .20f, .81f}, i == 2 ? .5f : 0.f, i == 0 ? .3f : 0.f);
            lay(out.trim, {c + .10f, .56f}, {c + .22f, .56f}, {c + .22f, .62f}, {c + .10f, .62f}, .006f, rgb(0xff9018), TURN);
        } else if (is("suv")) {
            lamp({c - .30f, .80f}, {c + .20f, .82f}, {c + .20f, .945f}, {c - .30f, .93f}, 2, true);
            tailLamp({c - .17f, .78f}, {c + .12f, .78f}, {c + .12f, 1.06f}, {c - .13f, 1.06f}, .25f, .22f);
        } else if (is("pickup")) {
            lamp({c - .27f, .78f}, {c + .15f, .78f}, {c + .15f, .97f}, {c - .27f, .97f}, 1, false);
            tailLamp({c - .13f, .72f}, {c + .07f, .72f}, {c + .07f, 1.08f}, {c - .13f, 1.08f}, .28f, .22f);
        } else if (d.id == "swat") {
            for (float x : {c - .22f}) roundLamp(x, .90f, .10f);
            tailLamp({c - .16f, .62f}, {c + .02f, .62f}, {c + .02f, .92f}, {c - .16f, .92f}, .3f, .2f);
            lay(out.trim, {c + .10f, .86f}, {c + .20f, .86f}, {c + .20f, .95f}, {c + .10f, .95f}, .006f, rgb(0xff9018), TURN);
        } else if (is("van")) {
            lamp({c - .36f, .70f}, {c + .22f, .76f}, {c + .22f, .90f}, {c - .36f, .82f}, 2, false);
            tailLamp({c - .11f, .80f}, {c + .05f, .80f}, {c + .05f, 1.04f}, {c - .11f, 1.04f}, .3f, .2f);
            for (float g : {0.05f}) { (void)g; }
        } else {
            lamp({c - .40f, .625f}, {c + .24f, .675f}, {c + .28f, .775f}, {c - .36f, .705f}, 2, true);
            tailLamp({c - .44f, .765f}, {c + .20f, .775f}, {c + .20f, .895f}, {c - .40f, .880f}, .24f, .20f);
        }
        // side markers
        float hw = lowDetail ? 0 : 1;
        if (hw > 0) {
            float ym = is("sports") ? .47f : is("van") || is("suv") || is("pickup") ? .66f : .53f;
            float R = d.wheelRadius + s.archGap, f = atZ(d.wheelbase * .5f + R + .10f), b = atZ(-d.wheelbase * .5f - R - .10f);
            band(out.trim, f - .11f, f, ym, ym + .03f, .005f, rgb(0xe07818), GLOSS);
            band(out.trim, b, b + .11f, ym, ym + .03f, .005f, rgb(0xb01810), GLOSS);
        }
    }

    // ------------------------------------------------------------ nose, tail and flanks
    void slats(float a1, float y0, float y1, int n, vec3 col, float t = 0.010f) { for (int i = 0; i < n; i++) { float y = lerpf(y0, y1, (i + .5f) / n); band(out.trim, 0, a1, y - t * .5f, y + t * .5f, 0.010f, col, CHROMED); } }
    void plate(float y, bool front) {
        if (lowDetail) return;
        tagged(front ? CarPart::PlateF : CarPart::PlateR, false, [&] { plateParts(y, front); });
    }
    void plateParts(float y, bool front) {
        float a = front ? 0.f : total();
        auto p = [&](float hw, float y0, float y1, float lift, vec3 c, MatParams m) { float x0 = front ? 0 : a - hw, x1 = front ? hw : a; band(out.trim, x0, x1, y0, y1, lift, c, m); };
        p(.165f, y - .083f, y + .083f, .008f, rgb(0x30343a), GLOSS);
        p(.152f, y - .073f, y + .073f, .011f, rgb(0xe8e6da), GLOSS);
        p(.152f, y + .045f, y + .066f, .013f, rgb(0x2878a8), GLOSS);
        for (int i = 0; i < 3; i++) { float x = .022f + i * .044f; band(out.trim, front ? x : a - x - .026f, front ? x + .026f : a - x, y - .040f, y + .030f, .013f, rgb(0x1a3a5a), MatParams()); }
    }
    void front() {
        const float c = W * 0.5f;
        const bool own = faceFront();
        if (own) {
        } else if (is("sports")) {
            band(out.trim, 0, c - .20f, .20f, .37f, .006f, BLACK, MatParams());
            lay(out.trim, {c - .12f, .22f}, {c + .14f, .24f}, {c + .12f, .40f}, {c - .10f, .36f}, .006f, BLACK, MatParams());
            slats(c - .20f, .21f, .36f, 4, rgb(0x3a3d42), .007f);
            band(out.trim, 0, c + .40f, .125f, .165f, .012f, BLACK, GLOSS); // splitter
        } else if (is("muscle")) {
            band(out.trim, 0, c - .10f, .54f, .75f, .005f, BLACK, MatParams());
            slats(c - .56f, .56f, .73f, 6, rgb(0x50545a), .008f);
            band(out.trim, 0, c - .08f, .752f, .764f, .008f, CHROME, CHROMED); band(out.trim, 0, c - .08f, .526f, .538f, .008f, CHROME, CHROMED);
            band(out.trim, 0, c + .30f, .36f, .47f, .020f, CHROME, CHROMED); // chrome bumper
            band(out.trim, 0, c - .24f, .22f, .32f, .006f, BLACK, MatParams());
        } else if (is("suv") || is("pickup")) {
            float x = c - .33f, y0 = is("suv") ? .72f : .66f, y1 = is("suv") ? .94f : .97f;
            band(out.trim, 0, x, y0, y1, .005f, BLACK, MatParams());
            if (is("suv")) { slats(x - .02f, y0, y1, 3, CHROME, .022f); }
            else { slats(x, y0, y1, 1, CHROME, .055f); band(out.trim, 0, x + .015f, y1 - .014f, y1 + .010f, .012f, CHROME, CHROMED); band(out.trim, 0, x + .015f, y0 - .010f, y0 + .014f, .012f, CHROME, CHROMED); }
            band(out.trim, 0, c + .34f, .40f, .58f, .014f, is("suv") ? rgb(0x2a2c30) : CHROME, is("suv") ? MatParams() : CHROMED);
            band(out.trim, 0, c - .30f, .43f, .53f, .018f, BLACK, MatParams());
            for (float sx : {1.f}) { (void)sx; lay(out.trim, {c - .20f, .45f}, {c - .04f, .45f}, {c - .04f, .53f}, {c - .20f, .53f}, .018f, rgb(0xf0f0e0), HEAD); }
        } else if (is("van")) {
            bool sw = d.id == "swat";
            band(out.trim, 0, c - (sw ? .38f : .42f), sw ? .78f : .60f, sw ? 1.02f : .78f, .005f, BLACK, MatParams());
            slats(c - .43f, sw ? .79f : .61f, sw ? 1.01f : .77f, sw ? 6 : 3, sw ? rgb(0x3a3f46) : rgb(0x70757b), .012f);
            band(out.trim, 0, c + (sw ? .20f : .40f), sw ? .42f : .30f, sw ? .66f : .52f, .016f, rgb(0x2a2c30), MatParams());
            if (!sw) band(out.trim, 0, c - .34f, .35f, .45f, .019f, BLACK, MatParams());
        } else {
            lay(out.trim, {0, .52f}, {c - .44f, .54f}, {c - .42f, .69f}, {0, .665f}, .005f, BLACK, MatParams());
            slats(c - .46f, .535f, .655f, 4, rgb(0x9a9ea4), .009f);
            band(out.trim, 0, c - .30f, .235f, .36f, .006f, BLACK, MatParams());
            slats(c - .32f, .245f, .35f, 2, rgb(0x34373b), .008f);
            lay(out.trim, {c - .22f, .25f}, {c - .02f, .26f}, {c - .02f, .37f}, {c - .20f, .35f}, .006f, BLACK, MatParams());
            if (!lowDetail) grid(out.trim, 14, 1, [&](float u, float v) { float t = u * 2 * PI; return skin(c - .12f + std::cos(t) * .036f * v, Y(.31f + std::sin(t) * .036f * v), .010f); }, rgb(0xe8ecf0), HEAD);
            if (!lowDetail) pod(out.trim, skin(0, Y(.60f), .012f).p, vec3(.05f, .032f, .010f), CHROME, CHROMED, .8f, 1); // badge
        }
        if (!own && (is("suv") || is("pickup"))) plate(.50f, true);
        // bonnet: shut lines, and what sits on it
        if (lowDetail) return;
        float a0 = atZ(L * 0.5f - s.bowF - s.cornF * 0.9f), a1 = atZ(ringF + 0.02f);
        auto onDeck = [&](float aa, float ab, float k0, float k1, float lift, vec3 col, MatParams m, MeshBuilder& mb, int nu = 12, int nk = 1) {
            grid(mb, nu, nk, [&](float u, float v) { float a = lerpf(aa, ab, u), k = lerpf(k0, k1, v); vec3 n = deckN(a, k); return Pt{deckP(a, k) + n * lift, n}; }, col, m);
        };
        onDeck(a0, a1, .905f, .915f, .002f, BLACK, MatParams(), out.trim, 18);
        if (is("muscle") && !form("classic") && !form("pony")) { // power bulge with twin nostrils, stripes along the car
            grid(out.paint, 14, 6, [&](float u, float v) {
                auto f = [&](float uu, float vv) { float a = lerpf(atZ(L * .39f), atZ(ringF + .22f), uu); float bump = .055f * std::sin(std::min(1.f, uu * 1.0f) * PI * .5f + .0f) * smoothstepf(1.f, .72f, vv) * smoothstepf(0.f, .12f, uu) * smoothstepf(1.f, .8f, uu); return deckP(a, vv * .40f) + vec3(0, .001f + bump, 0); };
                vec3 n = glm::cross(f(std::max(0.f, u - .03f), v) - f(std::min(1.f, u + .03f), v), f(u, std::min(1.f, v + .06f)) - f(u, std::max(0.f, v - .06f)));
                n = glm::normalize(n); return Pt{f(u, v), n.y < 0 ? -n : n};
            }, WHITE, MatParams(MAT_PAINT));
        }
        // wipers and the vents below the windscreen
        band2(out.trim, .02f, .88f);
        for (float x : {.06f, .42f}) {
            vec3 b = houseP(.02f + x * .9f, .03f) + vec3(0, .012f, .02f), e = houseP(std::min(.86f, .02f + x * .9f + .36f), .10f) + vec3(0, .014f, .02f);
            out.trim.addTube(b, e, .008f, .005f, 5, BLACK, MatParams());
            out.trim.addTube(vec3(-e.x, e.y, e.z), vec3(-b.x, b.y, b.z), .005f, .008f, 5, BLACK, MatParams());
            if (x < .1f) break;
        }
    }
    void band2(MeshBuilder& mb, float q0, float q1) { // black plastic at the foot of the windscreen
        grid(mb, 12, 1, [&](float u, float v) { vec3 e = houseP(lerpf(q0 * 0, q1, u), 0.f); float a = clampf(e.z + .015f + v * .07f, -L * .5f, L * .5f); return Pt{vec3(e.x, topAt(a) + .045f * (1 - std::pow(e.x / (W * .5f), 2.f)) + .004f, a), vec3(0, 1, 0.1f)}; }, BLACK, MatParams());
    }
    void rear() {
        const float c = W * 0.5f, E = total();
        bool tall = is("suv") || is("van") || is("pickup");
        const bool own = faceRear();
        if (own) {
        } else if (is("sports")) {
            band(out.trim, E - c + .10f, E, .13f, .33f, .007f, BLACK, MatParams());
            for (float x : {.12f, .30f, .48f}) band(out.trim, E - x - .008f, E - x + .008f, .14f, .30f, .030f, BLACK, GLOSS);
            plate(.47f, false);
        } else if (is("muscle")) {
            band(out.trim, E - c + .03f, E, .655f, .835f, .0025f, BLACK, GLOSS);
            band(out.trim, E - c - .28f, E, .38f, .49f, .020f, CHROME, CHROMED);
            plate(.58f, false);
        } else if (is("pickup")) {
            band(out.trim, E - c - .06f, E, .46f, .62f, .030f, CHROME, CHROMED); band(out.trim, E - .60f, E, .595f, .625f, .050f, BLACK, MatParams());
            plate(.54f, false);
            if (!lowDetail) { pod(out.trim, skin(E, Y(1.00f), .012f).p, vec3(.10f, .022f, .012f), BLACK, GLOSS, .5f, 1); for (float yy : {.70f, .92f}) seam(E - c + .16f, yy, E, yy); }
        } else if (is("van") || is("suv")) {
            band(out.trim, E - c - .30f, E, .34f, .56f, .014f, rgb(0x2a2c30), MatParams());
            plate(is("suv") ? .80f : .74f, false);
            if (is("van")) { seam(E, .58f, E, 1.03f, .012f); for (float yy : {.70f, .95f}) lay(out.trim, {E - c + .02f, yy}, {E - c + .12f, yy}, {E - c + .12f, yy + .04f}, {E - c + .02f, yy + .04f}, .010f, BLACK, GLOSS); pod(out.trim, skin(E - .06f, Y(.90f), .016f).p, vec3(.012f, .07f, .014f), BLACK, GLOSS); }
            else { band(out.trim, E - .24f, E, .925f, .945f, .012f, CHROME, CHROMED); seam(E - c + .20f, .60f, E, .60f); }
        } else {
            band(out.trim, E - c + .22f, E, .19f, .30f, .006f, BLACK, MatParams());
            band(out.trim, E - .30f, E, .885f, .897f, .008f, CHROME, CHROMED);
            plate(.70f, false);
            seam(E - c - .10f, .585f, E, .585f);
        }
        // boot lid edge
        if (!lowDetail && !tall) {
            float a0 = atZ(ringR - .05f), a1 = atZ(-L * .5f + s.bowR + s.cornR * .5f);
            grid(out.trim, 10, 1, [&](float u, float v) { float a = lerpf(a0, a1, u), k = lerpf(.872f, .882f, v); vec3 n = deckN(a, k); return Pt{deckP(a, k) + n * .002f, n}; }, BLACK, MatParams());
        }
        // tailpipes
        float y = is("sports") ? .235f : is("muscle") ? .25f : tall ? .30f : .235f, x = is("sports") ? .42f : W * 0.26f;
        if (d.clearance > .15f && !own) {
            vec3 e = skin(E - x, Y(std::max(y, s.sill + .03f)), 0).p; float r = is("sports") || is("muscle") ? .045f : .032f;
            bool both = is("sports") || is("muscle");
            for (float sx : {-1.f, 1.f}) {
                if (sx > 0 && !both) continue;
                vec3 a(sx * x, Y(y), e.z + .10f), b(sx * x, Y(y), e.z - .035f);
                out.trim.addTube(a, b, r, r * 1.05f, lowDetail ? 6 : 14, CHROME, CHROMED);
                grid(out.trim, lowDetail ? 6 : 14, 1, [&](float u, float v) { float t = u * 2 * PI; return Pt{vec3(std::fabs(b.x) + std::cos(t) * r * 1.04f * v, b.y + std::sin(t) * r * 1.04f * v, b.z + .012f), vec3(0, 0, -1)}; }, BLACK, MatParams(), sx > 0 ? 1 : 2);
            }
        }
    }
    void sides() {
        const float R = d.wheelRadius + s.archGap; const bool four = fourDoors();
        float lo = s.sill + .075f;
        auto hi = [&](float z) { return smoothTable(s.top, z / (L * .5f)) - s.edge; };
        // black sill along the bottom, with a raised step on the tall ones
        float a0 = atZ(d.wheelbase * .5f - R - .01f), a1 = atZ(-d.wheelbase * .5f + R + .01f);
        bool tall = is("suv") || is("pickup");
        tagged(CarPart::SillL, true, [&] {
        band(out.trim, a0, a1, s.sill, s.sill + (tall ? .10f : .045f), tall ? .012f : .005f, rgb(0x1c1d20), tall ? MatParams() : GLOSS);
        if (tall && !lowDetail) box(out.trim, vec3(W * .5f + .02f, Y(s.sill + .015f), 0), vec3(.075f, .018f, (d.wheelbase * .5f - R) * .92f), rgb(0x2a2c30), MatParams(), 3);
        });
        const bool rugged = d.clad || (tall && !form("lakeland")) || form("crossover") || form("wagon") || form("minivan");
        if (rugged) { tagged(CarPart::SillL, true, [&] { band(out.trim, a0, a1, s.sill, s.sill + .16f, .021f, rgb(0x2b2d30), MatParams()); }); band(out.trim, 0, atZ(d.wheelbase * .5f + R + .05f), s.sill, s.sill + .13f, .009f, rgb(0x2b2d30), MatParams()); band(out.trim, atZ(-d.wheelbase * .5f - R - .05f), total(), s.sill, s.sill + .13f, .009f, rgb(0x2b2d30), MatParams()); }
        if (rugged) // plastic wheel-arch lips
            for (float zc : {d.wheelbase * .5f, -d.wheelbase * .5f})
                tagged(zc > 0 ? CarPart::ArchFL : CarPart::ArchRL, true, [&] {
                grid(out.trim, lowDetail ? 8 : 22, 1, [&](float u, float v) { float t = PI * u, r = R + .072f * v; return skin(atZ(zc + r * std::cos(t)), Y(d.wheelRadius + r * std::sin(t)), .008f); }, rgb(0x222427), MatParams());
                });
        if (form("lakeland")) lay(out.trim, {a0 + .02f, s.sill + .060f}, {a1 - .02f, s.sill + .100f}, {a1 - .02f, s.sill + .128f}, {a0 + .02f, s.sill + .078f}, .016f, CHROME, CHROMED); // a bright line along the top of the plastic
        if (form("facet")) for (float zc : {d.wheelbase * .5f, -d.wheelbase * .5f}) { // arches in straight cuts
            const float r0 = R - .01f, r1 = R + .10f; const vec2 in[5] = {{1.f, -.35f}, {.86f, .52f}, {.42f, 1.f}, {-.42f, 1.f}, {-.86f, .52f}}; vec2 was[2]; for (int k = 0; k < 6; k++) { const vec2 q = k < 5 ? in[k] : vec2(-1.f, -.35f); const vec2 p0(zc + q.x * r0, d.wheelRadius + q.y * r0), p1(zc + q.x * r1 * 1.05f, d.wheelRadius + q.y * r1); if (k) lay(out.trim, {atZ(was[0].x), std::max(was[0].y, s.sill)}, {atZ(p0.x), std::max(p0.y, s.sill)}, {atZ(p1.x), std::max(p1.y, s.sill)}, {atZ(was[1].x), std::max(was[1].y, s.sill)}, .012f, rgb(0x1e2022), MatParams()); was[0] = p0; was[1] = p1; } }
        if (lowDetail) return;
        // doors
        const float axle = -d.wheelbase * .5f, Ra = R + (tall || d.clad ? .075f : .025f);
        auto line = [&](vec2 a, vec2 b) { seam(atZ(a.x), a.y, atZ(b.x), b.y, .009f); };
        auto shoulder = [&](float z) { // the gap goes on over the shoulder to the foot of the window
            float q0 = 1.f, q1 = 2.f; for (int i = 0; i < 18; i++) { float m = (q0 + q1) * .5f; if (houseP(m, 0.f).z > z) q0 = m; else q1 = m; }
            const vec3 a = skin(atZ(z), Y(hi(z)), .0035f).p, b = z < ringF - .02f && z > ringR + .02f ? houseP(q0, .02f) + vec3(.004f, .003f, 0) : vec3(a.x - s.edge, topAt(z), z), mid(lerpf(a.x, b.x, .30f), std::max(a.y, b.y - .004f) + .002f, z);
            grid(out.trim, 1, 6, [&](float u, float v) { vec3 p = glm::mix(glm::mix(a, mid, v), glm::mix(mid, b, v), v); return Pt{p + vec3(.003f, .003f, (u - .5f) * .007f), glm::normalize(vec3(1, 1, 0))}; }, BLACK, MatParams());
        };
        auto handle = [&](float z) {
            if (form("lakeland") || form("facet") || form("dart")) { const float yh = hi(z) - .115f, a = atZ(z); if (form("facet")) return; for (float e : {-1.f, 1.f}) { seam(a - .085f, yh + e * .017f, a + .085f, yh + e * .017f, .004f); seam(a + e * .085f, yh - .017f, a + e * .085f, yh + .017f, .004f); } return; } // let into the door
            float yh = hi(z) - (is("sports") ? .10f : .115f);
            pod(out.trim, skin(atZ(z), Y(yh), .014f).p, vec3(.013f, .014f, .078f), is("muscle") || is("pickup") ? CHROME : rgb(0x1c1e21), GLOSS, .55f);
        };
        // Down from the waist at z. Where a rear wheel is in the way it leans forward to the arch and follows it round. Gives where it reaches the sill.
        auto rearEdge = [&](float z) {
            auto ring = [&](float t) { return vec2(axle + Ra * std::cos(t), d.wheelRadius + Ra * std::sin(t)); };
            const float low = std::asin(clampf((lo - d.wheelRadius) / Ra, -1.f, 1.f));
            if (z >= axle + Ra || ring(low).x <= z) { line({z, lo}, {z, hi(z)}); return z; }
            const bool keep = z == doorR;
            float meet = std::acos(clampf((z - axle) / Ra, -1.f, 1.f)); meet = std::min(meet, .92f); // no further over the top than this
            const vec2 at = ring(meet), up(z, hi(z)); vec2 was = up; const vec2 bend(z, lerpf(at.y, up.y, .45f));
            for (int k = 1; k <= 8; k++) { float t = k / 8.f; vec2 p = glm::mix(glm::mix(up, bend, t), glm::mix(bend, at, t), t); line(was, p); if (keep) rearLine.push_back(was); was = p; }
            for (int k = 1; k <= 10; k++) { vec2 p = ring(lerpf(meet, low, k / 10.f)); line(was, p); if (keep) rearLine.push_back(was); was = p; }
            if (keep) rearLine.push_back(was);
            return was.x;
        };
        line({doorF, lo}, {doorF, hi(doorF)}); shoulder(doorF);
        const float endF = rearEdge(doorB); shoulder(doorB); line({doorF, lo}, {endF, lo}); handle(doorB + .14f);
        if (four) { const float endR = rearEdge(doorR); shoulder(doorR); line({doorB, lo}, {endR, lo}); float edge = doorR; const float yh = hi(doorR) - .115f; // where the edge has curved forward by the height of the handle
            for (size_t i = 0; i + 1 < rearLine.size(); i++) if (yh <= rearLine[i].y && yh >= rearLine[i + 1].y) edge = std::max(edge, rearLine[i + 1].x);
            handle(edge + .13f); }
        if (is("van") && d.id != "swat") { const float zs = std::max(doorB - 1.15f, axle + Ra + .02f); rearEdge(zs); line({doorB, lo}, {zs, lo}); handle(doorB - .13f); } // slides
        // fuel flap on the right rear wing
        const float zflap = four && !is("pickup") ? std::min(axle - .10f, doorR - .13f) : axle - .10f; float af = atZ(zflap), yf = hi(zflap) - .13f; // clear of the door
        if (!is("van")) { seam(af - .07f, yf - .06f, af + .07f, yf - .06f, .005f); seam(af - .07f, yf + .06f, af + .07f, yf + .06f, .005f); seam(af - .07f, yf - .06f, af - .07f, yf + .06f, .005f); seam(af + .07f, yf - .06f, af + .07f, yf + .06f, .005f); }
        out.capAt = skin(af, Y(yf)).p;
        // mirrors
        const float zm = std::min(ringF - .20f, doorF - .09f); float qm = 1.05f; while (qm < 1.6f && houseP(qm, .06f).z > zm + .06f) qm += .01f; vec3 b = house(qm, .06f).p; // on the door, at its front corner
         float ym = b.y + (tall || is("van") ? .12f : .07f);
        vec3 mc(W * .5f + (tall || is("van") ? .10f : .055f), ym, zm);
        vec3 mh = tall || is("van") ? vec3(.085f, .115f, .055f) : vec3(.095f, .062f, .060f);
        tagged(CarPart::MirrorL, true, [&] {
        pod(is("van") || is("pickup") ? out.trim : out.paint, mc, mh, is("van") || is("pickup") ? rgb(0x1c1d20) : WHITE, GLOSS, .55f);
        auto oval = [&](float r, float z, vec3 col, MatParams m, bool mirror = false) { // the glass follows the shape of its housing
            grid(out.trim, lowDetail ? 8 : 24, 1, [&](float u, float v) {
                float a = u * 2 * PI, c = std::cos(a), n = std::sin(a);
                return Pt{mc + vec3(std::copysign(std::pow(std::fabs(c), .5f), c) * mh.x * r * v, std::copysign(std::pow(std::fabs(n), .5f), n) * mh.y * r * v, z),
                          mirror ? glm::normalize(vec3(0.16f + 0.26f * c * v, 0.16f * n * v, -1)) : vec3(0, 0, -1)}; }, col, m); // a mirror's normals are where it looks
        };
        oval(.90f, -mh.z * .985f, rgb(0x101113), GLOSS); oval(.80f, -mh.z * 1.02f, rgb(0x55626e), lowDetail ? GLOSS : MatParams(MAT_DEFAULT, 0, 78, 8), !lowDetail);
        out.trim.addTube(vec3(b.x - .02f, b.y, zm + .02f), mc + vec3(-mh.x * .5f, -mh.y * .5f, 0), .018f, .014f, 6, BLACK, MatParams());
        out.trim.addTube(vec3(-mc.x + mh.x * .5f, mc.y - mh.y * .5f, mc.z), vec3(-b.x + .02f, b.y, zm + .02f), .014f, .018f, 6, BLACK, MatParams());
        });
    }

    // ------------------------------------------------------------ what makes each one itself
    void extras() {
        float roofTop = Y(s.roof) - .004f, zr = (s.za1 + s.zc1) * L * .25f;
        const vec3 red = rgb(0x8a1018), blue = rgb(0x10307a);
        auto bar = [&](float z) { // light bar: the game flashes these lenses
            barPos = vec3(0, roofTop + .095f, z);
            box(out.trim, vec3(0, roofTop + .035f, z), vec3(.60f, .018f, .10f), BLACK);
            pod(out.trim, vec3(.32f, roofTop + .095f, z), vec3(.29f, .058f, .125f), red, MatParams(MAT_GLASS), .35f, 2);
            pod(out.trim, vec3(.32f, roofTop + .095f, z), vec3(.29f, .058f, .125f), blue, MatParams(MAT_GLASS), .35f, 1);
        };
        if (is("taxi")) {
            pod(out.trim, vec3(0, roofTop + .10f, zr), vec3(.30f, .085f, .11f), rgb(0xfff0b8), MatParams(MAT_EMISSIVE, 2), .35f, 1);
            box(out.trim, vec3(0, roofTop + .012f, zr), vec3(.33f, .014f, .13f), BLACK);
            if (!lowDetail) { // chequers along the waist
                float a0 = atZ(d.wheelbase * .5f - .55f), a1 = atZ(-d.wheelbase * .5f + .55f), w = .055f; int n = (int)((a1 - a0) / w);
                for (int i = 0; i < n; i++) for (int j = 0; j < 2; j++) if ((i + j) & 1) { float a = a0 + i * w; band(out.trim, a, a + w, .66f + j * w, .66f + (j + 1) * w, .004f, BLACK, GLOSS); }
            }
        }
        if (is("police")) {
            bar(zr);
            // black doors, gold line, push bar
            const float zf = doorF, zb = std::max(doorR, -d.wheelbase * .5f + (d.wheelRadius + s.archGap) * .98f);
            float a0 = atZ(zf) + .006f, a1 = atZ(zb) - .006f;
            auto to = [&](float y) { // where the rear door ends at this height
                if (rearLine.size() < 2) return a1;
                for (size_t i = 0; i + 1 < rearLine.size(); i++) if (y <= rearLine[i].y && y >= rearLine[i + 1].y) return atZ(lerpf(rearLine[i].x, rearLine[i + 1].x, (rearLine[i].y - y) / std::max(rearLine[i].y - rearLine[i + 1].y, 1e-4f))) - .006f;
                return atZ(y > rearLine[0].y ? rearLine[0].x : rearLine.back().x) - .006f;
            };
            if (lowDetail) lay(out.trim, {a0, s.sill + .09f}, {a1, s.sill + .09f}, {a1, .885f}, {a0, .885f}, .0024f, rgb(0x15181d), GLOSS);
            else grid(out.trim, 40, 14, [&](float u, float v) { const float y = lerpf(s.sill + .09f, .885f, v); return skin(lerpf(a0, to(y), u), Y(y), .0024f); }, rgb(0x15181d), GLOSS);
            if (lowDetail) for (int i = 0; i < 5; i++) band(out.trim, a0, a1, lerpf(s.sill + .09f, .88f, i / 5.f), lerpf(s.sill + .09f, .88f, (i + 1) / 5.f), .030f, rgb(0x15181d), GLOSS); // in strips, to follow the curve
            band(out.trim, a0, lowDetail ? a1 : to(.615f), .605f, .625f, lowDetail ? .040f : .0045f, rgb(0xd0a030), GLOSS);
            if (!lowDetail) {
                Pt sh = skin(lerpf(a0, a1, .24f), Y(.75f), .005f); (void)sh;
                float as = lerpf(a0, a1, .25f); // shield on the front door
                lay(out.trim, {as - .015f, .655f}, {as + .015f, .655f}, {as + .055f, .80f}, {as - .055f, .80f}, .0048f, rgb(0xd0a030), GLOSS);
                lay(out.trim, {as - .010f, .672f}, {as + .010f, .672f}, {as + .042f, .787f}, {as - .042f, .787f}, .0058f, rgb(0x1a2a52), GLOSS);
                float z = L * .5f + .07f;
                for (float yy : {.42f, .62f}) out.trim.addTube(vec3(-.42f, Y(yy), z), vec3(.42f, Y(yy), z), .024f, .024f, 8, rgb(0x1a1b1d), GLOSS);
                box(out.trim, vec3(.30f, Y(.50f), z), vec3(.03f, .19f, .035f), rgb(0x1a1b1d), GLOSS, 3);
                vec3 b = house(1.05f, .10f, .05f).p; pod(out.trim, b, vec3(.05f, .05f, .06f), CHROME, CHROMED, .8f, 1); // spotlight
                out.trim.addTube(vec3(-.3f, roofTop, zr - .55f), vec3(-.3f, roofTop + .45f, zr - .62f), .005f, .002f, 5, BLACK, MatParams());
            }
        }
        if (d.id == "swat") {
            bar(s.za1 * L * .5f - .30f);
            float a0 = atZ(.9f), a1 = atZ(-L * .5f + .3f);
            band(out.trim, a0, a1, 1.02f, 1.12f, .006f, rgb(0xe8ecf0), GLOSS);
            if (!lowDetail) {
                float z = L * .5f + .09f;
                for (float yy : {.55f, .78f, 1.0f}) out.trim.addTube(vec3(-.70f, Y(yy), z), vec3(.70f, Y(yy), z), .035f, .035f, 8, rgb(0x24272b), GLOSS);
                box(out.trim, vec3(.62f, Y(.78f), z), vec3(.04f, .28f, .04f), rgb(0x24272b), GLOSS, 3);
                box(out.trim, vec3(W * .5f + .06f, Y(.36f), -.2f), vec3(.12f, .02f, 1.3f), rgb(0x24272b), MatParams(), 3); // running board
                for (int i = 0; i < 4; i++) { float z0 = .6f - i * .85f; grid(out.trim, 2, 2, [&](float u, float v) { return house(1.30f + i * .17f + u * .06f, .45f + v * .2f, .004f); }, BLACK, GLOSS); (void)z0; } // gun ports
                pod(out.trim, vec3(.0f, roofTop + .06f, -1.2f), vec3(.42f, .07f, .42f), rgb(0x24272b), GLOSS, .3f, 1); // roof hatch
            }
        }
        faceExtras();
        if ((is("suv") && !form("minivan") && !form("crossover") && !form("slope") && !form("pixel") && !form("sweep") && !form("facet")) || d.id == "trail") {
            float x = W * .5f - s.roofIn - .09f, z0 = s.za1 * L * .5f - .15f, z1 = s.zc1 * L * .5f + .2f;
            if (form("lakeland")) { x += .035f; for (float sx : {1.f, -1.f}) { pod(out.trim, vec3(sx * x, roofTop - .010f, (z0 + z1) * .5f), vec3(.015f, .016f, std::fabs(z0 - z1) * .5f - .16f), rgb(0xb8bcc2), CHROMED, .5f, 1); } } // rails that lie on the roof
            else for (float sx : {1.f, -1.f}) {
                out.trim.addTube(vec3(sx * x, roofTop + .030f, z1), vec3(sx * x, roofTop + .030f, z0), .017f, .017f, 8, STEEL, CHROMED);
                for (float w : {0.f, .5f, 1.f}) box(out.trim, vec3(sx * x, roofTop - .010f, lerpf(z0, z1, w)), vec3(.018f, .035f, .04f), BLACK);
            }
            if (!form("boxy") && d.id != "trail") pod(form("lakeland") ? out.paint : out.paint, vec3(0, roofTop - .015f, s.zc1 * L * .5f - .04f), vec3(W * .5f - s.roofIn - .09f, .018f, .12f), WHITE, GLOSS, .3f, 1); // tailgate spoiler
        }
        if (is("sports") && !form("mid")) {
            float z = -L * .5f + .27f, y = topAt(z) + .20f;
            tagged(CarPart::Wing, false, [&] {
            pod(out.trim, vec3(0, y, z), vec3(W * .44f, .017f, .135f), BLACK, GLOSS, .3f, 1, glm::mat3_cast(glm::angleAxis(.10f, vec3(1, 0, 0))), 16);
            box(out.trim, vec3(W * .44f, y - .01f, z), vec3(.010f, .06f, .14f), BLACK, GLOSS, 3);
            for (float sx : {1.f, -1.f}) out.trim.addPrism(vec3(sx * .46f, topAt(z) - .01f, z + .03f), .014f, .07f, .21f, .010f, .05f, -.03f, BLACK, GLOSS);
            });
            if (!lowDetail) { // side intake behind the door
                float zi = -d.wheelbase * .5f + d.wheelRadius + .40f, a = atZ(zi);
                lay(out.trim, {a - .06f, .34f}, {a + .10f, .38f}, {a + .06f, .62f}, {a + .01f, .62f}, .005f, BLACK, MatParams());
            }
        }
        if (form("classic")) for (float sx : {1.f, -1.f}) // tail fins, and chrome down the side
            pod(out.paint, vec3(sx * (W * .5f - .085f), topAt(-L * .36f) + .005f, -L * .365f), vec3(.032f, .080f, L * .130f), WHITE, GLOSS, .8f, 3 - (sx > 0 ? 2 : 1), glm::mat3_cast(glm::angleAxis(.035f, vec3(1, 0, 0))));
        if (form("classic") && !lowDetail) band(out.trim, atZ(L * .40f), atZ(-L * .42f), .70f, .722f, .008f, CHROME, CHROMED);
        if (form("box")) { // the load space stands on the frame behind the cab
            float z0 = -L * .5f + .03f, z1 = ringR - .10f, y0 = 1.13f, y1 = 3.02f, zc = (z0 + z1) * .5f, hz = (z1 - z0) * .5f, hx = W * .5f - .005f;
            box(out.trim, vec3(0, Y((y0 + y1) * .5f), zc), vec3(hx, (y1 - y0) * .5f, hz), rgb(0xe6e6e2), GLOSS, 3);
            for (float yy : {y0 + .03f, y1 - .03f}) box(out.trim, vec3(0, Y(yy), zc), vec3(hx + .012f, .035f, hz + .012f), STEEL, CHROMED, 3);
            if (!lowDetail) {
                for (float sx : {1.f, -1.f}) { box(out.trim, vec3(sx * hx, Y((y0 + y1) * .5f), z0 - .006f), vec3(.03f, (y1 - y0) * .5f, .02f), STEEL, CHROMED, 3); box(out.paint, vec3(sx * (hx + .004f), Y(1.95f), zc), vec3(.004f, .30f, hz - .12f), WHITE, MatParams(MAT_PAINT), 3); }
                for (int i = 0; i < 7; i++) box(out.trim, vec3(0, Y(y0 + .22f + i * .25f), z0 - .004f), vec3(hx - .05f, .008f, .010f), rgb(0x8a8c8e)); // roller door
                box(out.trim, vec3(0, Y(y0 + .14f), z0 - .02f), vec3(.12f, .02f, .02f), BLACK);
            }
        }
        if (form("dune")) { // roll bar with lamps
            float z = ringR - .14f, y0 = Y(1.10f), y1 = roofTop + .07f, x = W * .5f - .24f;
            for (float sx : {1.f, -1.f}) { out.trim.addTube(vec3(sx * x, y0, z), vec3(sx * (x - .10f), y1, z), .032f, .032f, lowDetail ? 6 : 10, BLACK, GLOSS); out.trim.addTube(vec3(sx * x, y0, z - .75f), vec3(sx * (x - .08f), y1 - .06f, z), .026f, .026f, lowDetail ? 6 : 10, BLACK, GLOSS); }
            out.trim.addTube(vec3(-(x - .10f), y1, z), vec3(x - .10f, y1, z), .032f, .032f, lowDetail ? 6 : 10, BLACK, GLOSS);
            if (!lowDetail) for (float px : {-.42f, -.14f, .14f, .42f}) { pod(out.trim, vec3(px, y1 + .085f, z), vec3(.085f, .075f, .05f), BLACK, GLOSS, .7f, px > 0 ? 1 : 2); pod(out.trim, vec3(px, y1 + .085f, z + .035f), vec3(.068f, .060f, .022f), rgb(0xe8ecf0), CHROMED, .8f, px > 0 ? 1 : 2); }
        }
        if (is("muscle") && !form("classic") && !lowDetail) {
            pod(out.paint, vec3(0, topAt(-L * .5f + .16f) + .048f, -L * .5f + .17f), vec3(W * .45f, .035f, .075f), WHITE, GLOSS, .4f, 1); // ducktail
        }
        if (is("pickup")) { // the bed
            float z0 = -L * .5f + .10f, z1 = ringR - .06f, top = topAt(-L * .25f) - .01f, floor = Y(d.wheelRadius * 2 + .06f), x = W * .5f - .115f;
            box(out.trim, vec3(0, floor, (z0 + z1) * .5f), vec3(x, .01f, (z1 - z0) * .5f), rgb(0x2a2c2f));
            for (float sx : {1.f, -1.f}) out.trim.addQuad(vec3(sx * x, floor, sx > 0 ? z0 : z1), vec3(sx * x, floor, sx > 0 ? z1 : z0), vec3(sx * x, top - .004f, sx > 0 ? z1 : z0), vec3(sx * x, top - .004f, sx > 0 ? z0 : z1), rgb(0x2a2c2f), MatParams());
            out.trim.addQuad(vec3(x, floor, z1), vec3(-x, floor, z1), vec3(-x, top - .004f, z1), vec3(x, top - .004f, z1), rgb(0x2a2c2f), MatParams());
            out.trim.addQuad(vec3(-x, floor, z0), vec3(x, floor, z0), vec3(x, top - .004f, z0), vec3(-x, top - .004f, z0), rgb(0x2a2c2f), MatParams());
            if (!lowDetail) for (int i = 0; i < 9; i++) box(out.trim, vec3(-x + .12f + i * (2 * x - .24f) / 8, floor + .014f, (z0 + z1) * .5f), vec3(.028f, .008f, (z1 - z0) * .5f - .02f), rgb(0x34373b));
        }
        if (sedanLike() && !is("police") && !lowDetail) pod(out.paint, vec3(0, roofTop - .035f, s.zc1 * L * .5f + .20f), vec3(.020f, .040f, .075f), WHITE, GLOSS, .8f, 1); // aerial fin
    }
};
} // namespace

// The maker's wing goes to the front of the trim, so that a car with another one can be drawn without it.
static void wingFirst(CarMeshes& c) {
    for (auto& t : c.tags) if (t.part == CarPart::Wing && t.mesh == 1) {
        std::vector<uint32_t> wing, rest; auto& ix = c.trim.idx; const size_t doors = c.door[0].first[1] ? c.door[0].first[1] : ix.size();
        for (size_t i = 0; i + 2 < doors; i += 3) { auto& to = ix[i] >= t.v0 && ix[i] < t.v1 ? wing : rest; to.insert(to.end(), ix.begin() + i, ix.begin() + i + 3); }
        c.wingEnd = (uint32_t)wing.size();
        std::copy(rest.begin(), rest.end(), std::copy(wing.begin(), wing.end(), ix.begin()));
        return;
    }
}
void buildCar(const VehicleDef& d, CarMeshes& near_, CarMeshes& far_, vec3& seat, float& seatDrop, vec3& lightBar, vec3& eye) {
    CarBuilder a(d, near_, 0); a.build(); seat = a.seat(); seatDrop = a.drop(); lightBar = a.lightBar(); eye = a.eye(); a.spoilerSpot();
    CarBuilder b(d, far_, 1); b.build();
    wingFirst(near_); wingFirst(far_);
}

// Wheels: radius 1, width 1 along Y, the same from both sides.
void buildWheel(MeshBuilder& mb, WheelStyle style, bool lowDetail, int wall_) {
    const int N = lowDetail ? 12 : 32;
    auto spin = [&](const std::vector<vec2>& prof, vec3 col, MatParams m, float side) { // (radius, y) pairs, outside to inside
        for (size_t k = 0; k + 1 < prof.size(); k++) {
            vec2 a = prof[k], b = prof[k + 1], t = glm::normalize(b - a), n(t.y, -t.x);
            uint32_t base = (uint32_t)mb.verts.size();
            for (int i = 0; i <= N; i++) {
                float an = 2 * PI * i / N; vec3 c(std::cos(an), 0, std::sin(an));
                for (vec2 q : {a, b}) mb.vertex(c * q.x + vec3(0, q.y * side, 0), c * n.x + vec3(0, n.y * side, 0), col, {0, 0}, m);
            }
            for (int i = 0; i < N; i++) {
                uint32_t p = base + i * 2;
                vec3 pa(mb.verts[p].pos[0], mb.verts[p].pos[1], mb.verts[p].pos[2]), pb(mb.verts[p + 1].pos[0], mb.verts[p + 1].pos[1], mb.verts[p + 1].pos[2]), pc(mb.verts[p + 3].pos[0], mb.verts[p + 3].pos[1], mb.verts[p + 3].pos[2]), pd(mb.verts[p + 2].pos[0], mb.verts[p + 2].pos[1], mb.verts[p + 2].pos[2]);
                vec3 g = glm::cross(pc - pa, pd - pb), nn(mb.verts[p].normal[0], mb.verts[p].normal[1], mb.verts[p].normal[2]);
                if (glm::dot(g, nn) > 0) mb.quad(p, p + 1, p + 3, p + 2); else mb.quad(p, p + 2, p + 3, p + 1);
            }
        }
    };
    bool chunky = style == WheelStyle::Truck;
    float rim = chunky ? .58f : style == WheelStyle::Sport ? .74f : .67f;
    { static const float GROW[] = {-.085f, 0.f, .055f, .105f}; rim = std::clamp(rim + GROW[std::clamp(wall_, 0, 3)], .54f, .85f); } // the lower the tyre, the bigger the rim inside it
    const vec3 tyre = rgb(0x1a1a1b), wall = rgb(0x202021);
    const MatParams M(MAT_PAINT), R(MAT_PAINT, 0, 0, 55); // R: takes the rim colour
    vec3 metal = style == WheelStyle::Sport ? rgb(0x34373b) : style == WheelStyle::Steel ? rgb(0x9a9ea4) : rgb(0xb4b8bd);
    for (float sd : {1.f, -1.f}) {
        spin({{1.f, 0.f}, {1.f, .34f}, {.965f, .45f}, {.90f, .495f}}, tyre, MatParams(), sd);
        spin({{.90f, .495f}, {.80f, .50f}, {rim + .02f, .475f}}, wall, MatParams(), sd);
        spin({{rim + .02f, .485f}, {rim - .035f, .47f}, {rim - .05f, .40f}}, style == WheelStyle::Blade ? rgb(0x1c1d1f) : metal, style == WheelStyle::Blade ? M : R, sd);
        if (lowDetail) { spin({{rim - .03f, .38f}, {0.f, .36f}}, metal * .8f, R, sd); continue; }
        spin({{rim - .05f, .40f}, {rim - .07f, .02f}}, rgb(0x3a3c40), M, sd);     // barrel
        spin({{rim - .05f, .02f}, {0.f, .02f}}, rgb(0x101112), MatParams(), sd);   // back
        spin({{rim * .80f, .12f}, {rim * .34f, .12f}}, rgb(0x7c8086), M, sd);      // brake disc
        auto spoke = [&](float an, float half, float r0, float r1, float y0, float y1, vec3 col, bool own = false) { // tapered bar with bevelled flanks
            mat3 rot = glm::mat3_cast(glm::angleAxis(-an, vec3(0, 1, 0)));
            auto P = [&](float r, float z, float y) { return rot * vec3(r, 0, z) + vec3(0, y * sd, 0); };
            float w0 = half, w1 = half * .72f;
            auto Q = [&](vec3 a, vec3 b, vec3 c, vec3 dd) { if (sd > 0) mb.addQuad(a, b, c, dd, col, own ? M : R); else mb.addQuad(dd, c, b, a, col, own ? M : R); };
            Q(P(r0, w0 * .7f, y0), P(r1, w1 * .7f, y1), P(r1, -w1 * .7f, y1), P(r0, -w0 * .7f, y0));
            Q(P(r0, w0, y0 - .10f), P(r1, w1, y1 - .10f), P(r1, w1 * .7f, y1), P(r0, w0 * .7f, y0));
            Q(P(r0, -w0 * .7f, y0), P(r1, -w1 * .7f, y1), P(r1, -w1, y1 - .10f), P(r0, -w0, y0 - .10f));
        };
        float edge = rim - .045f;
        if (style == WheelStyle::Alloy) for (int i = 0; i < 5; i++) { float a = 2 * PI * i / 5; spoke(a - .13f, .045f, .10f, edge, .37f, .43f, metal); spoke(a + .13f, .045f, .10f, edge, .37f, .43f, metal); }
        else if (style == WheelStyle::Sport) for (int i = 0; i < 10; i++) spoke(2 * PI * i / 10, .036f, .10f, edge, .30f, .45f, metal);
        else if (style == WheelStyle::Muscle) for (int i = 0; i < 5; i++) spoke(2 * PI * i / 5, .115f, .12f, edge, .34f, .42f, metal);
        else if (style == WheelStyle::Truck) for (int i = 0; i < 6; i++) spoke(2 * PI * i / 6, .085f, .12f, edge, .32f, .38f, metal);
        else if (style == WheelStyle::Blade) for (int i = 0; i < 5; i++) { // five black wedges, each with a bright machined blade leaning into the turn
            const float a = 2 * PI * i / 5; spoke(a, .165f, .10f, edge, .33f, .40f, rgb(0x17181a), true); spoke(a - .15f, .040f, .13f, edge, .375f, .455f, rgb(0xc4c8cc), true); spoke(a + .23f, .026f, .30f, edge, .36f, .435f, rgb(0xc4c8cc), true); }
        else { spin({{edge, .36f}, {.42f, .43f}, {.30f, .40f}}, metal, R, sd); for (int i = 0; i < 10; i++) spoke(2 * PI * i / 10, .035f, .44f, .56f, .432f, .41f, rgb(0x202225)); }
        spin({{style == WheelStyle::Steel ? .31f : .17f, .38f}, {.12f, .46f}, {0.f, .47f}}, style == WheelStyle::Steel ? rgb(0x54585e) : metal * .85f, M, sd);
        if (style != WheelStyle::Steel) for (int i = 0; i < 5; i++) { float a = 2 * PI * (i + .5f) / 5; vec3 c(std::cos(a) * .115f, .445f * sd, std::sin(a) * .115f); mb.addBox(c, vec3(.014f, .02f, .014f), rgb(0x202225), M, 0, true); }
    }
    if (chunky && !lowDetail) // tread blocks
        for (int i = 0; i < 28; i++) for (float sd : {1.f, -1.f}) { float a = 2 * PI * (i + (sd > 0 ? .5f : 0)) / 28; mb.addOrientedBox(vec3(std::cos(a) * .995f, sd * .36f, std::sin(a) * .995f), vec3(.022f, .12f, .060f), glm::mat3_cast(glm::angleAxis(-a, vec3(0, 1, 0))), tyre, MatParams()); }
}
