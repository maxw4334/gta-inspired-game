#include <chrono>
#include "game/axle.h"
#include "world/worldgen.h"
#include "game/vehicle.h"
#include "game/driver_assist.h"
#include "audio/audio.h"
#include "game/clip_motion.h"
#include "game/car_mesh.h"
#include "game/car_damage.h"
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <nlohmann/json.hpp>

using namespace JPH;

RefConst<Shape> planeShape(int kind); // plane.cpp

static vec3 parseHex(const std::string& s) {
    unsigned v = 0;
    sscanf(s.c_str() + (s[0] == '#' ? 1 : 0), "%x", &v);
    return rgb(v);
}

bool VehicleLibrary::loadDefs() {
    std::string text;
    if (!loadGameFile("data/vehicles.json", text)) { LOGE("Missing data/vehicles.json"); return false; }
    auto j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded()) { LOGE("vehicles.json parse error"); return false; }
    for (auto& v : j["vehicles"]) {
        VehicleDef d;
        d.id = v.value("id", "car"); d.name = v.value("name", d.id); d.style = v.value("style", "sedan"); d.body = v.value("body", ""); d.face = v.value("face", ""); d.rear = v.value("rear", ""); d.flare = v.value("flare", 0.f); d.wheelPick = v.value("wheels", -1); d.clad = v.value("clad", false);
        { const std::string by = v.value("power", ""); d.ev = by == "ev"; d.hybrid = by == "hybrid"; const std::string sound = v.value("powertrain_audio", ""); d.combustion = sound.empty() ? !d.ev : sound != "ev"; d.ecvt = sound == "hybrid_ecvt"; if ((sound == "ev") != d.ev || (sound.rfind("hybrid", 0) == 0) != d.hybrid) LOGE("%s: sounds like %s but is driven by %s", v.value("id", "").c_str(), sound.c_str(), by.c_str()); } d.motor = v.value("motor", 0.f); d.motorForce = v.value("motorForce", 0.f);
        if (v.contains("gears")) d.gears = v["gears"].get<std::vector<float>>();
        d.downforce = v.value("downforce", 0.05f);
        d.mass = v.value("mass", 1400.f);
        auto sz = v["size"]; d.size = vec3(sz[0], sz[1], sz[2]);
        d.clearance = v.value("clearance", 0.3f); d.wheelRadius = v.value("wheelRadius", 0.34f); d.wheelWidth = v.value("wheelWidth", 0.24f);
        d.wheelbase = v.value("wheelbase", 2.75f); d.track = v.value("track", 1.58f);
        d.torque = v.value("torque", 450.f); d.maxRpm = v.value("maxRpm", 6000.f); d.drive = v.value("drive", "fwd");
        for (int k = 0; k < (int)EngineKind::COUNT; k++) if (v.value("engine", "four") == ENGINE_NAMES[k]) d.engine = k;
        d.maxSteer = v.value("maxSteer", 0.6f); d.suspFreq = v.value("suspFreq", 1.6f); d.grip = v.value("grip", 1.2f);
        d.comHeight = v.value("comHeight", 0.45f); d.comForward = v.value("comForward", 0.05f); d.suspDamp = v.value("suspDamp", 0.5f);
        d.antiRoll = v.value("antiRoll", 6.f); d.topSpeed = v.value("topSpeed", 50.f); d.rearGrip = v.value("rearGrip", 1.05f);
        d.tailGrip = v.value("tailGrip", 0.75f); d.stability = v.value("stability", 1.6f);
        d.brakes = v.value("brakes", 1.5f);
        d.centre = axle::centreOf(v.value("centre", std::string("clutch")).c_str()); d.locked = d.centre == axle::Locked; d.dirtGrip = v.value("dirt", d.locked ? 1.10f : d.clad ? 1.06f : 1.f); d.esc = v.value("esc", true);
        d.frontShare = clampf(v.value("frontShare", .45f), .05f, .95f);
        d.transferShare = clampf(v.value("transferShare", .35f), 0.f, 1.f);
        d.tyreProfile = clampf(v.value("tyreProfile", 50.f), 25.f, 85.f);
        d.escThreshold = clampf(v.value("escThreshold", .14f), .07f, .35f);
        d.weight = v.value("weight", 1);
        for (auto& c : v["colors"]) d.colors.push_back(parseHex(c.get<std::string>()));
        if (d.colors.empty()) d.colors.push_back(vec3(0.8f));
        defs.push_back(d);
    }
    LOGI("Loaded %zu vehicle types", defs.size());
    return !defs.empty();
}

// The pieces that can come off, as meshes of their own.
static void loadParts(Renderer& r, VehicleDef& d) {
    const CarMeshes& c = *d.nearSource;
    for (int p = 0; p < (int)CarPart::COUNT; p++) {
        MeshBuilder out;
        for (auto& t : c.tags) {
            if ((int)t.part != p && !(t.sided && (int)t.part + 1 == p)) continue;
            const MeshBuilder& src = t.mesh == 0 ? c.paint : c.trim;
            std::map<uint32_t, uint32_t> remap;
            auto mine = [&](uint32_t i) { return i >= t.v0 && i < t.v1 && (!t.sided || (src.verts[i].pos[0] > 0) == ((int)t.part == p)); };
            for (size_t k = 0; k + 2 < src.idx.size(); k += 3) {
                if (!mine(src.idx[k]) || !mine(src.idx[k + 1]) || !mine(src.idx[k + 2])) continue;
                for (int j = 0; j < 3; j++) {
                    uint32_t i = src.idx[k + j];
                    auto it = remap.find(i);
                    if (it == remap.end()) {
                        it = remap.emplace(i, (uint32_t)out.verts.size()).first; out.verts.push_back(src.verts[i]);
                        vec3 q(src.verts[i].pos[0], src.verts[i].pos[1], src.verts[i].pos[2]); out.bmin = glm::min(out.bmin, q); out.bmax = glm::max(out.bmax, q);
                    }
                    out.idx.push_back(it->second);
                }
            }
        }
        if (out.empty()) continue;
        vec3 m = (out.bmin + out.bmax) * 0.5f;
        for (auto& v : out.verts) for (int j = 0; j < 3; j++) v.pos[j] -= m[j];
        out.bmin -= m; out.bmax -= m;
        d.partAt[p] = m; d.partMesh[p] = r.createMesh(out);
    }
}

// Things people carry on the roof, standing on y = 0.
static void buildRoofLoads(Renderer& r, GpuMesh** out) {
    const vec3 bar = rgb(0x24262a); const MatParams P, G(MAT_PAINT);
    for (int k = 0; k < 3; k++) {
        MeshBuilder m;
        for (float z : {-0.42f, 0.42f}) { m.addBox(vec3(0, 0.055f, z), vec3(0.52f, 0.014f, 0.022f), bar, G); for (float x : {-0.50f, 0.50f}) m.addBox(vec3(x, 0.018f, z), vec3(0.022f, 0.045f, 0.035f), bar, P); }
        if (k == 0) { m.addBox(vec3(0.10f, 0.20f, -0.05f), vec3(0.34f, 0.115f, 0.78f), rgb(0x2c2e33), G); m.addBox(vec3(0.10f, 0.325f, -0.05f), vec3(0.29f, 0.030f, 0.70f), rgb(0x2c2e33), G); m.addBox(vec3(0.10f, 0.205f, -0.05f), vec3(0.345f, 0.008f, 0.785f), rgb(0x9a9ea4), G); }
        if (k == 1) for (int b = 0; b < 2; b++) { // surfboards
            const int N = 14; float x = b ? 0.24f : -0.24f, y = 0.10f; vec3 col = b ? rgb(0xf2c040) : rgb(0xf4f2ec);
            uint32_t v0 = (uint32_t)m.verts.size();
            for (int i = 0; i <= N; i++) { float t = i / (float)N, z = lerpf(-1.05f, 1.05f, t), w = 0.245f * std::pow(std::sin(clampf(t, 0.004f, 0.996f) * PI), 0.55f), rise = 0.10f * std::pow(t, 5.f);
                m.vertex(vec3(x - w, y + rise, z), glm::normalize(vec3(-0.5f, 1, 0)), col, {0, 0}, G); m.vertex(vec3(x, y + rise + 0.035f, z), vec3(0, 1, 0), i % 14 == 7 ? col * 0.5f : col, {0, 0}, G); m.vertex(vec3(x + w, y + rise, z), glm::normalize(vec3(0.5f, 1, 0)), col, {0, 0}, G); m.vertex(vec3(x, y + rise - 0.025f, z), vec3(0, -1, 0), col, {0, 0}, G); }
            for (int i = 0; i < N; i++) for (int j = 0; j < 4; j++) { uint32_t a = v0 + i * 4 + j, c = v0 + i * 4 + (j + 1) % 4; m.quad(a, a + 4, c + 4, c); }
        }
        if (k == 2) for (float x : {-0.26f, 0.26f}) { for (float s : {-0.17f, 0.17f}) m.addBox(vec3(x + s, 0.11f, 0.05f), vec3(0.018f, 0.035f, 1.25f), rgb(0xb8bcc0), G); for (int i = 0; i < 8; i++) m.addBox(vec3(x, 0.11f, -1.05f + i * 0.31f), vec3(0.16f, 0.014f, 0.014f), rgb(0xb8bcc0), G); }
        out[k] = r.createMesh(m);
    }
}

// One unit to each side: the car says how wide. Lip, ducktail, street wing, race wing. Paint first, then black.
static void buildSpoilers(Renderer& r, GpuMesh** out) {
    const vec3 white(1), black = rgb(0x101114); const MatParams G(MAT_PAINT);
    // a blade across the car: a section in y and z swept from side to side, with a little curve to it
    auto blade = [&](MeshBuilder& m, std::vector<vec2> sec, vec3 col, float half, float bow, float dip) {
        const int N = 18, K = (int)sec.size();
        for (int k = 0; k < K; k++) {
            const vec2 a = sec[k], b = sec[(k + 1) % K]; vec2 e = b - a; const vec3 n = glm::normalize(vec3(0, -e.y, e.x));
            uint32_t was[2]{};
            for (int i = 0; i <= N; i++) { const float x = lerpf(-half, half, i / (float)N), t = x / half, z = bow * t * t, y = -dip * t * t; uint32_t v[2];
                v[0] = m.vertex(vec3(x, a.y + y, a.x + z), n, col, {0, 0}, G); v[1] = m.vertex(vec3(x, b.y + y, b.x + z), n, col, {0, 0}, G);
                if (i) m.quad(was[0], v[0], v[1], was[1]);
                was[0] = v[0]; was[1] = v[1]; }
        }
        for (float s : {-1.f, 1.f}) { uint32_t v0 = 0; for (int k = 0; k < K; k++) { uint32_t v = m.vertex(vec3(s * half, sec[k].y - dip, sec[k].x + bow), vec3(s, 0, 0), col, {0, 0}, G); if (!k) v0 = v; } for (int k = 1; k + 1 < K; k++) { if (s > 0) m.tri(v0, v0 + k, v0 + k + 1); else m.tri(v0, v0 + k + 1, v0 + k); } }
    };
    for (int k = 0; k < 4; k++) {
        MeshBuilder p, t; // sections run (z, y): front foot, top, tail
        if (k == 0) blade(p, {{.09f, -.01f}, {-.06f, .035f}, {-.085f, .036f}, {-.075f, -.03f}}, white, 1, .05f, .012f);
        if (k == 1) blade(p, {{.16f, -.015f}, {.04f, .025f}, {-.08f, .100f}, {-.115f, .100f}, {-.095f, -.04f}}, white, 1, .06f, .025f);
        if (k == 2) { blade(p, {{.10f, .145f}, {.05f, .172f}, {-.10f, .178f}, {-.13f, .172f}, {-.05f, .150f}}, white, .97f, .03f, .0f);
            for (float s : {-1.f, 1.f}) p.addPrism(vec3(s * .84f, -.03f, .0f), .035f, .09f, .19f, .8f * .035f, .07f, 0, white, G); }
        if (k == 3) { blade(t, {{.16f, .300f}, {.08f, .325f}, {-.10f, .352f}, {-.17f, .350f}, {-.06f, .315f}}, black, 1.04f, .0f, .0f);
            for (float s : {-1.f, 1.f}) { t.addBox(vec3(s * 1.05f, .30f, -.01f), vec3(.012f, .085f, .19f), black, G); t.addPrism(vec3(s * .55f, -.03f, .02f), .014f, .08f, .35f, .011f, .05f, -.02f, black, G); } }
        out[k * 2] = p.empty() ? nullptr : r.createMesh(p); out[k * 2 + 1] = t.empty() ? nullptr : r.createMesh(t);
    }
}

bool VehicleLibrary::load(Renderer& r) {
    if (!loadDefs()) return false;
    double t0 = nowMs(); size_t tris = 0, fineTris = 0;
    for (auto& d : defs) {
        d.nearSource = std::make_shared<CarMeshes>(); d.farSource = std::make_shared<CarMeshes>();
        CarMeshes &full = *d.nearSource, &cheap = *d.farSource;
        buildCar(d, full, cheap, d.seat, d.seatDrop, d.lightBar, d.eye);
        d.paintMesh = r.createMesh(full.paint); d.trimMesh = r.createMesh(full.trim); d.glassMesh = r.createMesh(full.glass);
        d.cabinMesh = r.createMesh(full.cabin); d.fineMesh = r.createMesh(full.fine); d.screenMesh = full.screen.empty() ? nullptr : r.createMesh(full.screen); d.steerMesh = r.createMesh(full.steering); d.needleMesh = r.createMesh(full.needle); fineTris += full.fine.idx.size() / 3;
        d.farPaint = r.createMesh(cheap.paint); d.farTrim = r.createMesh(cheap.trim);
        d.spoilerAt = full.spoilerAt; d.spoilerHalf = full.spoilerHalf; d.wingEnd = full.wingEnd; d.farWingEnd = cheap.wingEnd;
        d.cabinF = full.cabinF; d.cabinR = full.cabinR; d.deckLow = -(d.size.y - d.clearance) * 0.5f + 0.12f;
        loadParts(r, d);
        tris += (full.paint.idx.size() + full.trim.idx.size() + full.glass.idx.size()) / 3;
        d.wheelStyle = d.wheelPick >= 0 ? d.wheelPick : d.id == "swat" || d.style == "suv" || d.style == "pickup" ? (int)WheelStyle::Truck : d.style == "sports" ? (int)WheelStyle::Sport
                     : d.style == "muscle" ? (int)WheelStyle::Muscle : d.style == "sedan" ? (int)WheelStyle::Alloy : (int)WheelStyle::Steel;
    }
    for (int k = 0; k < 3; k++) { // little pictures for the dash: pump, battery, engine; a couple of centimetres across
        MeshBuilder m; const MatParams P; auto bar = [&](float x, float y, float w, float h) { const float u = 0.00072f; const float x0 = (x - 12) * u, y1 = (10 - y) * u, x1 = x0 + w * u, y0 = y1 - h * u; m.addQuad(vec3(x0, y0, 0), vec3(x1, y0, 0), vec3(x1, y1, 0), vec3(x0, y1, 0), vec3(1), P); m.addQuad(vec3(x1, y0, 0), vec3(x0, y0, 0), vec3(x0, y1, 0), vec3(x1, y1, 0), vec3(1), P); };
        if (k == 0) { bar(3, 0, 13, 3); bar(3, 9, 13, 9); bar(3, 3, 2.5f, 6); bar(13.5f, 3, 2.5f, 6); bar(1, 18, 17, 3); bar(16, 10, 5, 2); bar(19, 12, 2, 6); bar(19, 16, 5, 2); bar(22, 5, 2, 11); }
        if (k == 1) { bar(0, 4, 24, 3); bar(0, 16, 24, 3); bar(0, 7, 3, 9); bar(21, 7, 3, 9); bar(4, 1, 4, 3); bar(16, 1, 4, 3); bar(5, 10.7f, 5, 1.8f); bar(14, 10.7f, 5, 1.8f); bar(15.6f, 9.1f, 1.8f, 5); }
        if (k == 2) { bar(5, 5, 16, 13); bar(8, 0, 10, 2.4f); bar(12, 2, 3, 3); bar(21, 8, 3, 9); bar(24, 6, 2.4f, 11); bar(2, 10, 3, 3); bar(-0.5f, 6, 2.5f, 10); }
        dashLamp[k] = r.createMesh(m);
    }
    buildRoofLoads(r, roofLoad); buildSpoilers(r, spoiler); { MeshBuilder m; uint32_t v[4]; int i = 0; for (vec2 c : {vec2(-1, -1), vec2(-1, 1), vec2(1, 1), vec2(1, -1)}) v[i++] = m.vertex(vec3(c.x, 0, c.y), vec3(0, 1, 0), vec3(1), c, MatParams(MAT_GLOW)); m.quad(v[0], v[1], v[2], v[3]); glowPatch = r.createMesh(m); MeshBuilder t; t.addBox(vec3(0), vec3(1), vec3(1), MatParams(MAT_NEON)); glowTube = r.createMesh(t); }
    for (int i = 0; i < (int)WheelStyle::COUNT; i++)
        for (int l = 0; l < 2; l++) for (int k = 0; k < 4; k++) { MeshBuilder w; buildWheel(w, (WheelStyle)i, l == 1, k); wheelMesh[i][l][k] = r.createMesh(w); }
    LOGI("Cars built in %.0f ms, %zu triangles each on average, cabins %zu", nowMs() - t0, tris / std::max<size_t>(defs.size(), 1), fineTris / std::max<size_t>(defs.size(), 1));
    return true;
}

void VehicleLibrary::destroy(Renderer& r) {
    for (auto& d : defs) for (GpuMesh* m : {d.paintMesh, d.trimMesh, d.glassMesh, d.farPaint, d.farTrim, d.cabinMesh, d.fineMesh, d.screenMesh, d.steerMesh, d.needleMesh}) r.destroyMesh(m);
    for (auto& d : defs) for (GpuMesh* m : d.partMesh) r.destroyMesh(m);
    for (auto& w : wheelMesh) for (auto& l : w) for (auto*& m : l) { r.destroyMesh(m); m = nullptr; }
    for (auto*& m : roofLoad) { r.destroyMesh(m); m = nullptr; }
    for (auto*& m : dashLamp) { r.destroyMesh(m); m = nullptr; }
    for (auto*& m : spoiler) { r.destroyMesh(m); m = nullptr; }
    r.destroyMesh(glowPatch); r.destroyMesh(glowTube); glowPatch = glowTube = nullptr;
    defs.clear();
}

const VehicleDef* VehicleLibrary::get(const std::string& id) const {
    for (auto& d : defs) if (d.id == id) return &d;
    return defs.empty() ? nullptr : &defs[0];
}

const VehicleDef* VehicleLibrary::randomCivilian(Rng& rng) const {
    int total = 0;
    for (auto& d : defs) total += d.weight;
    int pick = rng.irange(0, std::max(0, total - 1));
    for (auto& d : defs) { if (pick < d.weight) return &d; pick -= d.weight; }
    return &defs[0];
}

// Mostly the maker's colours, each a little its own; otherwise what people really drive: whites, greys and blacks, then everything else.
vec3 VehicleLibrary::randomPaint(const VehicleDef& d, Rng& r) {
    vec3 c = d.colors[r.next() % d.colors.size()];
    if (d.colors.size() == 1) return c; // taxis and police
    if (!r.chance(0.45f)) {
        float t = r.f(), g = t < 0.24f ? r.range(0.86f, 0.95f) : t < 0.42f ? r.range(0.07f, 0.14f) : r.range(0.25f, 0.72f);
        c = vec3(g) * vec3(1.f, 1.f, r.range(0.98f, 1.03f));
        if (t > 0.66f) { float h = r.f() * 6.f, s = r.range(0.35f, 0.85f), v = r.range(0.22f, 0.80f); auto k = [&](float n) { float x = std::fmod(n + h, 6.f); return v - v * s * clampf(std::min(x, 4.f - x), 0.f, 1.f); }; c = vec3(k(5), k(3), k(1)); }
    }
    return glm::clamp(c * r.range(0.92f, 1.07f), vec3(0.02f), vec3(0.97f));
}

void Vehicle::dress(Rng& r) {
    const std::string &s = def.style, &b = def.body;
    livery = (uint32_t)(r.f() * r.f() * 7.99f) << 3; // some are washed less often than others
    if (def.colors.size() == 1) return;
    bool tall = s == "suv" || s == "van" || s == "pickup";
    float t = r.f(); int scheme = 0; // 1 roof, 2 twin stripes, 3 lower half, 4 side stripe, 5 roof and lower half
    if (b == "classic") scheme = t < 0.6f ? 1 : t < 0.75f ? 5 : 0;
    else if (b == "box") scheme = t < 0.5f ? 4 : 0;
    else if (b == "hatch" || b == "crossover") scheme = t < 0.28f ? 1 : t < 0.36f ? 2 : 0;
    else if (s == "sports" || s == "muscle" || b == "coupe") scheme = t < 0.20f ? 2 : t < 0.30f ? 1 : t < 0.36f ? 4 : 0;
    else if (tall) scheme = t < 0.14f ? 3 : t < 0.24f ? 1 : t < 0.32f ? 4 : 0;
    if (b == "facet" || b == "lakeland") scheme = b == "lakeland" && t < 0.25f ? 1 : 0;
    livery |= (uint32_t)scheme | (r.next() % 8u) << 6;
    if (r.chance(0.55f) && def.wheelPick != (int)WheelStyle::Blade) {
        static const int8_t CAR[] = {0, 1, 2, 4}, BIG[] = {3, 3, 0, 4};
        wheelChoice = tall && def.wheelPick < 0 ? BIG[r.next() % 4] : CAR[r.next() % 4];
    }
    if ((s == "suv" || b == "wagon" || b == "avant" || b == "station" || b == "hatch") && r.chance(0.20f)) load = r.chance(0.5f) ? 0 : 1;
    if (s == "van" && r.chance(0.35f)) load = 2;
}

// ---------------------------------------------------------------- vehicle
// How the pull rises and falls with the revs, by engine: from standstill to the red line.
static const float TORQUE[(int)EngineKind::COUNT][6] = { // at 0, 20, 40, 60, 80, 100 % of the revs
        {.62f, .80f, .93f, 1.f, .97f, .78f},  // four
        {.65f, .84f, .96f, 1.f, .93f, .72f},  // cab
        {.70f, .86f, .97f, 1.f, .95f, .78f},  // six
        {.82f, .95f, 1.f, .98f, .88f, .68f},  // v8: strong from the bottom
        {.76f, .90f, 1.f, 1.f, .92f, .76f},   // cruiser
        {.86f, 1.f, 1.f, .92f, .80f, .60f},   // truck
        {.52f, .70f, .84f, .95f, 1.f, .92f},  // sports: lives at the top
        {.80f, .96f, 1.f, .93f, .82f, .62f},  // van
        {.92f, 1.f, .98f, .88f, .74f, .55f}}; // diesel
static void torqueCurve(int kind, LinearCurve& c) {
    c.Clear();
    for (int i = 0; i < 6; i++) c.AddPoint(i * 0.2f, TORQUE[kind][i]);
}
static float pullAt(int kind, float revs) { const float x = clampf(revs, 0.f, 1.f) * 5.f; const int i = std::min((int)x, 4); return lerpf(TORQUE[kind][i], TORQUE[kind][i + 1], x - i); }
// What the engine gives near the top of its revs, in watts: the drag is set against this.
static float enginePower(const VehicleDef& d) { return d.torque * lerpf(TORQUE[d.engine][4], TORQUE[d.engine][5], 0.25f) * d.maxRpm * 0.85f / 9.55f; }

static float topPower(const VehicleDef& d) { return (d.ev ? 0.f : enginePower(d)) + d.motor * (d.ev ? 950.f : 600.f); }
// An electric motor: its full push from a standstill, until its power runs out, and then ever less.
static float motorPull(const VehicleDef& d, float road) { return std::min(d.motorForce, d.motor * 1000.f / std::max(road, 1.f)) * saturate((d.topSpeed * 1.04f - road) / 2.f); }

Vehicle::Vehicle(Physics& p, const VehicleDef& d, vec3 pos, float yaw, vec3 col) : maker(&d), own(d), paint(col), phys(p) {
    float Hb = d.size.y - d.clearance;
    bodyHalfH = Hb * 0.5f;
    // Collision hull: full-width lower body, narrower cabin on top. A car can rest on its wheels or its roof but
    // not balanced on its side: the sloped cabin tips it one way or the other.
    float bx = d.size.x * 0.5f, bz = d.size.z * 0.5f;
    float cx = bx - (d.style == "van" || d.body == "box" ? 0.1f : 0.26f), cz = d.style == "van" || d.body == "box" ? bz - 0.15f : bz * 0.62f;
    Array<Vec3> pts;
    for (float sx : {-1.f, 1.f})
        for (float sz : {-1.f, 1.f}) {
            pts.push_back(Vec3(sx * bx, -bodyHalfH, sz * bz));
            pts.push_back(Vec3(sx * bx, 0.f, sz * bz));
            pts.push_back(Vec3(sx * cx, bodyHalfH, sz * cz));
        }
    ConvexHullShapeSettings hull(pts, 0.04f);
    ShapeSettings::ShapeResult hr = hull.Create();
    RefConst<Shape> base = hr.IsValid() ? hr.Get() : RefConst<Shape>(new BoxShape(Vec3(bx, bodyHalfH, bz), 0.05f));
    // Centre of mass at its own height above the road: this is what makes the body lean in corners, dive under
    // braking and squat under power. Lower than a real car's, so it takes a kerb or a crash to tip one over.
    RefConst<Shape> shape = OffsetCenterOfMassShapeSettings(Vec3(0, -bodyHalfH - d.clearance + d.comHeight, d.comForward), base).Create().Get();
    if (d.plane >= 0) shape = planeShape(d.plane);
    quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
    vec3 start = pos + vec3(0, d.clearance + bodyHalfH + 0.05f, 0);
    BodyCreationSettings bcs(shape, toJR(start), toJ(q), EMotionType::Dynamic, Layers::MOVING);
    bcs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    bcs.mMassPropertiesOverride.mMass = d.mass;
    bcs.mFriction = 0.5f;
    bcs.mLinearDamping = 0.f; // air drag and rolling resistance are applied in prePhysics
    bcs.mAngularDamping = 0.15f; if (d.plane >= 0) { bcs.mMotionQuality = EMotionQuality::LinearCast; bcs.mFriction = 0.35f; }
    body = phys.bodies().CreateAndAddBody(bcs, EActivation::DontActivate);

    buildDrive();
    curPos = prevPos = start;
    curRot = prevRot = q;
    for (auto& m : wheelLocal) m = mat4(1.f);
    postPhysics();
    prevPos = curPos; prevRot = curRot;
}

VehicleDef Vehicle::tuned(const VehicleDef& stock, const CarMods& m) {
    static const float ENGINE[] = {1.f, 1.10f, 1.20f, 1.32f}, TURBO[] = {1.f, 1.08f, 1.16f}, BRAKES[] = {1.f, 1.06f, 1.12f, 1.18f};
    static const float TYRES[] = {1.f, 1.06f, 1.12f, 0.95f}, WET[] = {1.f, 0.97f, 0.80f, 1.03f}, DIRT[] = {1.f, 0.96f, 0.84f, 1.22f};
    static const float DROP[] = {0, 0.025f, 0.050f}, STIFF[] = {1.f, 1.14f, 1.30f}, ROLL[] = {1.f, 1.3f, 1.6f}, CORNER[] = {1.f, 1.015f, 1.03f};
    VehicleDef d = stock;
    const float k = ENGINE[m.engine] * TURBO[m.turbo];
    d.torque *= k; d.motor *= k; d.motorForce *= k; d.topSpeed *= std::cbrt(k); // the same air to push aside
    d.brakes *= BRAKES[m.brakes];
    d.grip *= TYRES[m.tyres] * CORNER[m.springs]; d.wetGrip = WET[m.tyres]; d.dirtGrip *= DIRT[m.tyres];
    d.drop = std::min(DROP[m.springs], d.clearance * 0.3f); d.suspFreq *= STIFF[m.springs]; d.antiRoll *= ROLL[m.springs];
    if (m.profile) { // less rubber between rim and road: answers sooner and holds a little more, but every edge comes through and loose ground is worse
        static const float WALL[] = {0, -12.f, -20.f, 15.f}, G[] = {1.f, 1.015f, 1.025f, 0.98f}, D[] = {1.f, 0.95f, 0.88f, 1.10f};
        d.tyreProfile = clampf(d.tyreProfile + WALL[m.profile], 20.f, 85.f); d.grip *= G[m.profile]; d.dirtGrip *= D[m.profile];
    }
    return d;
}

void Vehicle::fit(const CarMods& m) {
    const bool figures = m.engine != mods.engine || m.turbo != mods.turbo || m.brakes != mods.brakes || m.tyres != mods.tyres || m.springs != mods.springs || m.profile != mods.profile;
    mods = m; mods.clamp(); wallShown = -1;
    if (!figures) return;
    own = tuned(*maker, mods);
    dropDrive(); buildDrive();
    gearNow = 1; shiftWait = shiftTime = 0; revsShown = 900;
    phys.bodies().ActivateBody(body);
}

void Vehicle::dropDrive() {
    phys.system()->RemoveStepListener(constraint);
    phys.system()->RemoveConstraint(constraint);
}

void Vehicle::buildDrive() {
    const VehicleDef& d = def;
    VehicleConstraintSettings vs;
    vs.mMaxPitchRollAngle = JPH_PI; // no limit: a car that goes over lands on its roof instead of hanging at 80 degrees
    float attachY = -bodyHalfH + d.wheelRadius + 0.1f;
    float restLen = d.clearance + 0.1f - d.drop;                                   // wheel position when standing still
    float sag = 9.81f / std::pow(2.f * PI * d.suspFreq, 2.f);             // how far the car's weight squeezes the springs
    float fz = d.wheelbase * 0.5f, hx = d.track * 0.5f;
    vec3 wp[4] = {{hx, attachY, fz}, {-hx, attachY, fz}, {hx, attachY, -fz}, {-hx, attachY, -fz}};
    if (d.plane >= 0) wp[0].x = 0.22f, wp[1].x = -0.22f; // the nose wheel: a pair close together
    for (int i = 0; i < 4; i++) {
        WheelSettingsWV* w = new WheelSettingsWV;
        bool front = i < 2;
        w->mPosition = toJ(wp[i]);
        w->mRadius = d.wheelRadius; w->mWidth = d.wheelWidth;
        w->mInertia = 0.9f * std::max(1.f, std::pow(d.mass / 1400.f, 1.5f) * (d.wheelRadius * d.wheelRadius) / 0.1156f); // the library passes drive through the wheel's own spin: a light wheel on a heavy car only scrabbles
        w->mSuspensionMinLength = std::max(0.05f, restLen - 0.13f);
        w->mSuspensionMaxLength = restLen + sag;
        w->mSuspensionSpring.mFrequency = d.suspFreq;
        w->mSuspensionSpring.mDamping = d.suspDamp;
        w->mMaxSteerAngle = front ? d.maxSteer : 0.f;
        w->mMaxHandBrakeTorque = front ? 0.f : 6000.f;
        w->mMaxBrakeTorque = 60000.f; // always enough: the pedal works through the tyre's share of grip, below
        // Sideways grip builds with the slip angle, peaks, then falls away gently: past the peak the car is sliding.
        // The rear peaks sooner and holds a touch more, which keeps the car settled until it is provoked.
        float peak = front ? 8.0f : 7.2f, mu = d.grip * (front ? 1.f : d.rearGrip);
        peak *= 1.f + .15f * axle::flex(d.wheelWidth, d.tyreProfile);
        w->mLateralFriction.Clear();
        w->mLateralFriction.AddPoint(0, 0); w->mLateralFriction.AddPoint(peak * 0.5f, (front ? 0.73f : 0.68f) * mu); w->mLateralFriction.AddPoint(peak, mu);
        w->mLateralFriction.AddPoint(peak * 2.2f, 0.95f * mu); w->mLateralFriction.AddPoint(35, 0.82f * mu); w->mLateralFriction.AddPoint(90, 0.78f * mu);
        w->mLongitudinalFriction.Clear();
        w->mLongitudinalFriction.AddPoint(0, 0); w->mLongitudinalFriction.AddPoint(0.08f, 1.05f * d.grip); w->mLongitudinalFriction.AddPoint(0.3f, d.grip); w->mLongitudinalFriction.AddPoint(1, 0.85f * d.grip);
        vs.mWheels.push_back(w);
    }
    // Note: Jolt treats +X as the wheel's left in this layout; front-left is index 0.
    // Jolt adds the bar's impulse to the spring solver as a velocity, which makes it many times stiffer than the number
    // says. Undo that, so antiRoll is what it claims to be: N/m for each kg of car.
    float omega = 2.f * PI * d.suspFreq, corner = d.mass * 0.28f, dtStep = 1.f / 60.f;
    float arb = d.antiRoll * d.mass / (dtStep * (2.f * corner * d.suspDamp * omega + dtStep * corner * omega * omega));
    vs.mAntiRollBars.resize(2);
    vs.mAntiRollBars[0].mLeftWheel = 0; vs.mAntiRollBars[0].mRightWheel = 1; vs.mAntiRollBars[0].mStiffness = arb * 1.15f;
    vs.mAntiRollBars[1].mLeftWheel = 2; vs.mAntiRollBars[1].mRightWheel = 3; vs.mAntiRollBars[1].mStiffness = arb * 0.85f;

    WheeledVehicleControllerSettings* c = new WheeledVehicleControllerSettings;
    c->mEngine.mMaxTorque = d.torque;
    c->mEngine.mMaxRPM = d.maxRpm;
    c->mEngine.mMinRPM = 900.f;
    torqueCurve(d.engine, c->mEngine.mNormalizedTorque);
    c->mTransmission.mMode = ETransmissionMode::Manual; // shiftGears() decides
    c->mTransmission.mClutchStrength = d.torque * 0.12f; // a firm bite: about 80 rpm of slip at full pull
    c->mTransmission.mGearRatios.clear();
    for (float g : d.gears) c->mTransmission.mGearRatios.push_back(g);
    c->mTransmission.mReverseGearRatios = {-3.2f};
    // final drive: top gear reaches the top speed a little before the engine runs out of revs
    finalDrive = (d.maxRpm * 0.92f * 2.f * PI / 60.f) * d.wheelRadius / (d.topSpeed * d.gears.back());
    c->mEngine.mInertia = 0.35f;
    if (d.drive == "awd") {
        c->mDifferentials.resize(2);
        c->mDifferentials[0].mLeftWheel = 0; c->mDifferentials[0].mRightWheel = 1; c->mDifferentials[0].mEngineTorqueRatio = d.frontShare;
        c->mDifferentials[1].mLeftWheel = 2; c->mDifferentials[1].mRightWheel = 3; c->mDifferentials[1].mEngineTorqueRatio = 1.f-d.frontShare;
    } else {
        c->mDifferentials.resize(1);
        bool front = d.drive == "fwd";
        c->mDifferentials[0].mLeftWheel = front ? 0 : 2; c->mDifferentials[0].mRightWheel = front ? 1 : 3;
    }
    for (auto& diff : c->mDifferentials) { diff.mDifferentialRatio = finalDrive; diff.mLimitedSlipRatio = 1.25f; }
    c->mDifferentialLimitedSlipRatio = 1.3f;
    vs.mController = c;

    Body* b = phys.system()->GetBodyLockInterfaceNoLock().TryGetBody(body);
    constraint = new VehicleConstraint(*b, vs);
    // wheels roll on the world only: if they gripped other cars too, a crush of cars climbs over itself
    static const SpecifiedObjectLayerFilter worldOnly(Layers::NON_MOVING);
    auto* tester = new VehicleCollisionTesterCastCylinder(Layers::MOVING, 0.05f);
    tester->SetObjectLayerFilter(&worldOnly);
    constraint->SetVehicleCollisionTester(tester);
    constraint->SetNumStepsBetweenCollisionTestInactive(8);
    phys.system()->AddConstraint(constraint);
    phys.system()->AddStepListener(constraint);
    // A tyre has one budget of grip to share between turning and driving/braking. The shares are softened from the
    // real thing: braking still leaves some steering, and only the handbrake takes nearly everything from the rear.
    constraint->SetCombineFriction([](uint, float&, float&, const Body&, const SubShapeID&) {}); // tyre figures are the grip on the road
    static_cast<WheeledVehicleController*>(constraint->GetController())->SetTireMaxImpulseCallback(
        [this](uint i, float& outLong, float& outLat, float suspImpulse, float longFriction, float latFriction, float longSlip, float, float) {
            if (braking && !(handbrakeOn && i >= 2)) longFriction = def.grip * def.brakes * pedal * consoleBrakeScale * raceBrakes * (i < 2 ? 1.10f : 0.74f) * brakeFeel; // the front axle does most of it; anti-lock: stopping force follows the pedal, whatever the wheel is doing
            if (held > 0) { outLong = outLat = 0; return; } // moved by hand: the tyres only carry it
            float wheelK = gripScale * wheelGrip[i] * devGrip;
            outLong = longFriction * suspImpulse * (braking ? lerpf(1.f, wheelK, 0.6f) : wheelK); // the pedal still works in the rain
            if (direct && !braking && drives(i)) outLong = 0; // drive() has pushed already
            float used = outLong > 0 ? std::fabs(constraint->GetWheel(i)->GetLongitudinalLambda()) / std::max(outLong, 1e-3f) : 0.f;
            used = std::max(used, driveUse[i]);
            float left = std::sqrt(std::max(0.f, 1.f - used * used));
            float keep = i < 2 ? (braking ? brakeTurn : playerDriving && drives(i) ? 0.70f : 0.88f) /* front wheels that pull have less left to steer with */ : (handbrakeOn ? 0.30f : braking ? 0.82f : def.tailGrip);
            if (i >= 2 && tuck > 0 && !braking && !handbrakeOn) keep = 0.80f;
            const bool loose = treadSpin > 0.8f && drives(i) && playerDriving; // the power breaks the tail away, and stability control has to catch it
            if (i >= 2 && loose && tailFree > 0 && !handbrakeOn && !braking && driftHold <= 0) keep = std::min(keep, lerpf(def.tailGrip, 0.60f, tailFree)); // spinning rear tires have little left to hold the tail with
            if (i >= 2 && !handbrakeOn && !braking && longSlip < 0.12f && !loose) keep = std::max(keep, 0.85f); // tail only goes once the wheels spin up
            if (i >= 2 && driftHold > 0 && !handbrakeOn) keep = std::max(keep, 0.90f); // a tail that slides by the book below, not by chance
            outLat = latFriction * suspImpulse * wheelK * bite * std::max(left, keep) * (i >= 2 ? tailLoose * devRear : 1.f) * (i >= 2 && tuck > 0 && !braking ? 1.f - 0.13f * tuck : 1.f);
        });
}

int Vehicle::wallLook() const {
    static const int BY[] = {0, 1, 2, -1};
    return std::clamp((maker->tyreProfile >= 62.f ? 0 : maker->tyreProfile > 42.f ? 1 : 2) + BY[wallShown >= 0 ? wallShown : mods.profile], 0, 3);
}
// Off the pedal the motor turns into a dynamo: slows the car, and fills the battery. The lamps come on when it is more than coasting.
float Vehicle::regen() const { return !playerDriving || appliedThrottle > 0.05f || braking || !(def.ev || def.hybrid) ? 0.f : (def.ev ? 1.15f : 0.45f) * saturate((speed() - 1.0f) / 4.f) * (1.f - 0.8f * smoothstepf(0.90f, 1.f, fuel)); } // a full battery has no room for it
int Vehicle::fuelLevel() const { return fuel < 0.05f ? 2 : fuel < 0.15f ? 1 : 0; }
int Vehicle::engineLevel() const { const float w = dmg ? dmg->engineWear : 0.f; return w > 0.65f ? 2 : w >= 0.25f ? 1 : 0; }
bool Vehicle::engineDead() const { return dmg && dmg->engineWear >= 0.985f; }
int Vehicle::bendBudget = 0;
float Vehicle::peakPower(const VehicleDef& d) { return topPower(d); }
CarDamage& Vehicle::damage() { if (!dmg) dmg = std::make_unique<CarDamage>(def); return *dmg; }
float Vehicle::condition() const { return 0.55f * (1.f - (dmg ? dmg->bodyWear : 0.f)) + 0.25f * (1.f - (dmg ? dmg->engineWear : 0.f)) + 0.20f * saturate(health / HEALTH); }
void Vehicle::repair() { dmg.reset(); health = HEALTH; flatTyres = false; flats = 0; burnTimer = -1.f; }
bool Vehicle::popTyre(int i) { if (flats >> i & 1) return false; flats |= 1 << i; flatTyres = true; return true; }
vec3 Vehicle::wheelAt(int i) const { return position() + rotation() * vec3(wheelLocal[i][3]); }
int Vehicle::tyreOnRay(vec3 from, vec3 dir, float reach, float& at) const {
    const quat inv = glm::conjugate(rotation()); const vec3 o = inv * (from - position()), d = inv * dir; int best = -1; at = reach;
    for (int i = 0; i < 4; i++) {
        const vec3 c(wheelLocal[i][3]); const float side = c.x > 0 ? 1.f : -1.f, half = def.wheelWidth * 0.5f + 0.02f, r = def.wheelRadius * 1.02f;
        if (d.x * side < -0.05f) { const float t = (c.x + side * half - o.x) / d.x; const vec3 q = o + d * t - c; if (t > 0 && t < at && q.y * q.y + q.z * q.z < r * r) { at = t; best = i; continue; } } // the side wall
        const float a = d.y * d.y + d.z * d.z; if (a < 1e-4f) continue; // the tread, from in front or behind
        const float b = (o.y - c.y) * d.y + (o.z - c.z) * d.z, e = (o.y - c.y) * (o.y - c.y) + (o.z - c.z) * (o.z - c.z) - r * r, k = b * b - a * e; if (k < 0) continue;
        const float t = (-b - std::sqrt(k)) / a; if (t > 0 && t < at && std::fabs(o.x + d.x * t - c.x) < half) { at = t; best = i; }
    }
    return best;
}

Vehicle::~Vehicle() {
    dropDrive();
    phys.bodies().RemoveBody(body);
    phys.bodies().DestroyBody(body);
    for (auto& d : doorBody) phys.setDoor(d, nullptr);
}

int Vehicle::wheelsDown() const { int n = 0; for (auto& w : wheels) n += w.contact; return n; }
float Vehicle::yawRate() const { return phys.bodies().GetAngularVelocity(body).GetY(); }
vec3 Vehicle::velocity() const { return fromJ(phys.bodies().GetLinearVelocity(body)); }

float Vehicle::rpm() const {
    auto* c = static_cast<const WheeledVehicleController*>(constraint->GetController());
    return c->GetEngine().GetCurrentRPM();
}
int Vehicle::gear() const { return gearNow; }

void Vehicle::setInput(const VehicleInput& in, float dt) {
    input = in;
    // Keyboard-friendly steering: the wheel takes a moment to turn, a little longer at speed, and returns quicker.
    float target = clampf(in.steer, -1, 1);
    float k = saturate((speed() - 8.f) / 30.f);
    float heavy = std::pow(clampf(1400.f / def.mass, 0.4f, 1.1f), 0.35f); // big ones answer more slowly
    heavy *= 1.f - 0.10f * axle::flex(def.wheelWidth, def.tyreProfile); // a tall tyre wall winds up before it turns the car
    float rate = heavy * (std::fabs(target) < std::fabs(steerSmoothed) || target * steerSmoothed < 0 ? lerpf(10.f, 8.f, k) : lerpf(5.4f, 4.2f, k));
    steerSmoothed += clampf(target - steerSmoothed, -rate * dt, rate * dt);
}

bool Vehicle::drives(int i) const { return !((def.drive == "fwd" && i >= 2) || (def.drive == "rwd" && i < 2)); }

// The engine's pull, put down where each driven tyre meets the road and never more than that tyre can hold. Pushing down there,
// below the middle of the car, is what sits it back on its springs.
void Vehicle::drive(float pedal) {
    auto& bi = phys.bodies();
    float grip[4] = {}, all = 0;
    for (int i = 0; i < 4; i++) {
        driveUse[i] = 0;
        if (!drives(i) || !constraint->GetWheel(i)->HasContact()) continue;
        all += grip[i] = std::max(0.f, constraint->GetWheel(i)->GetSuspensionLambda()) * 60.f * def.grip * gripScale * wheelGrip[i] * devGrip;
    }
    // More than they can hold: the tame ones chirp and are reined in, the muscle car lights its rear tyres up and they push less
    const float want = enginePull * devPower * std::fabs(pedal) * (1.f - escCut), over = all > 1.f ? want / all : 2.f, free_ = !playerDriving || def.drive == "fwd" || (def.drive == "awd" && def.frontShare >= 0.5f) ? 0.f : saturate((topPower(def) / def.mass - 70.f) / 90.f), // a lot of power at the back
                wild = std::max(saturate((0.80f - def.tailGrip) / 0.2f), free_ * std::max(!def.esc || esc == 0 ? 0.85f : esc == 1 ? 0.45f : 0.f, 0.5f * saturate((0.9f - gripScale) / 0.2f))); // spins its wheels in the wet, and in the dry with nobody minding it
    tailFree = free_ * (!def.esc || esc == 0 ? 1.f : esc == 1 ? 0.55f : 0.35f * saturate((0.9f - gripScale) / 0.2f));
    const float spin = over > 1.f ? std::min(over - 1.f, 1.2f) * lerpf(1.2f, 9.f, wild) : 0.f;
    treadSpin += (spin - treadSpin) * expDecay(spin > treadSpin ? 7.f : 9.f, 1.f / 60.f);
    if (all <= 1.f || pedal == 0) return;
    const float put = std::min(want, all * lerpf(0.96f, 0.86f, wild * saturate(treadSpin / 3.f)));
    const float frontCapacity = grip[0]+grip[1], rearCapacity = grip[2]+grip[3];
    const bool awd = def.drive == "awd", front = def.frontShare >= 0.5f; // the axle that is always driven
    if (awd) {
        const float main = front ? frontCapacity : rearCapacity, asks = want * (front ? def.frontShare : 1.f - def.frontShare);
        const float spinning = std::max(asks / std::max(main, 1.f) - 0.92f, 0.f);
        centreLock = axle::centre((axle::Centre)def.centre, centreLock, std::min(spinning, 1.f), std::fabs(pedal), std::fabs(forwardSpeed()), offRoad || gripScale < 0.75f, 1.f / 60.f);
        if (!def.locked && spinning > 0.05f) treadSpin = std::max(treadSpin, std::min(spinning, 1.f) * 3.f * (1.f - centreLock)); // until it bites, that axle scrabbles alone
    }
    const auto pull = axle::split(put, frontCapacity, rearCapacity, def.frontShare, def.transferShare * centreLock);
    for (int i = 0; i < 4; i++) {
        if (grip[i] <= 0) continue;
        const float available = i < 2 ? frontCapacity : rearCapacity;
        const float f = def.drive == "awd" ? (i < 2 ? pull.front : pull.rear) * (grip[i] / available) : put * grip[i] / all;
        driveUse[i] = f / grip[i];
        vec3 along = fromJ(static_cast<WheelWV*>(constraint->GetWheel(i))->GetContactLongitudinal());
        bi.AddForce(body, toJ(along * (pedal > 0 ? f : -f)), constraint->GetWheel(i)->GetContactPosition());
    }
    bi.ActivateBody(body);
}

// Stability control. The nose swings further than asked: the outer front wheel is braked, which turns it back. It ploughs straight
// on instead: the inner rear one, which turns it in. Both also take some of the engine away. Real forces at real tyres, so what
// it can do depends on the weight that is on that wheel.
void Vehicle::steady(float w, float want, float slide, float hold, int grounded) {
    escWork = std::max(0.f, escWork - 1.f / 60.f * 3.f); escCut = std::max(0.f, escCut - 1.f / 60.f * 2.5f);
    if (!playerDriving || !def.esc || esc == 0 || handbrakeOn || grounded < 3 || drift > 0.3f || driftHold > 0) return;
    const bool sport = esc == 1; int wheel = -1; float work = 0;
    if (w * (w - want) > 0) { work = axle::intervention(w - want, slide, hold); if (sport) work = std::max(0.f, work * 1.6f - 0.6f); wheel = w > 0 ? 1 : 0; } // + = turning left: its outside is the right
    else if (std::fabs(want) - std::fabs(w) > 0.22f && speed() > 9.f) { pushing += 1.f / 60.f; if (pushing > 0.25f) { work = saturate((std::fabs(want) - std::fabs(w) - 0.22f) / 0.5f) * (sport ? 0.25f : 0.6f); wheel = want > 0 ? 2 : 3; } }
    else pushing = 0;
    if (wheel < 0 || work < 0.04f || !constraint->GetWheel(wheel)->HasContact()) return;
    const float load = std::max(0.f, constraint->GetWheel(wheel)->GetSuspensionLambda()) * 60.f;
    const vec3 along = fromJ(static_cast<WheelWV*>(constraint->GetWheel(wheel))->GetContactLongitudinal());
    phys.bodies().AddForce(body, toJ(along * (-0.55f * work * load * def.grip * gripScale * wheelGrip[wheel] * (forwardSpeed() > 0 ? 1.f : -1.f))), constraint->GetWheel(wheel)->GetContactPosition());
    escWork = std::max(escWork, work); escCut = std::max(escCut, work * (sport ? 0.35f : 0.65f));
}

// The gearbox: changes on road speed and throttle, so it kicks down when you floor it, holds a gear while pulling, and
// is not confused by wheelspin. The clutch slips a little pulling away and lets go for a moment during a change.
void Vehicle::shiftGears(float forwardIn, float dt) {
    auto* c = static_cast<WheeledVehicleController*>(constraint->GetController());
    auto& t = c->GetTransmission();
    float road = std::fabs(forwardSpeed()), thr = std::fabs(forwardIn);
    auto revs = [&](int g) { return road / def.wheelRadius * 9.55f * finalDrive * t.mGearRatios[g - 1]; };
    int g = gearNow, top = (int)t.mGearRatios.size();
    if (forwardIn < -0.01f) g = -1;
    else if (forwardIn > 0.01f && g < 1) g = 1;
    else if (g > 0) {
        thrSmooth += (thr - thrSmooth) * expDecay(thr > thrSmooth ? 10.f : 2.5f, dt);
        shiftWait = std::max(0.f, shiftWait - dt);
        const bool driver = playerDriving && !gentle && !handbrakeOn;
        const int lower = driver ? driver_assist::exitGear(g, thr, braking, def.maxRpm, revs) : g;
        if (lower < g && (shiftWait <= 0 || (braking && shiftTime <= 0))) {
            g = lower;
            shiftWait = 0.28f;
        } else if (shiftWait <= 0 && !(driver && braking)) {
            if (g < top && (revs(g) > def.maxRpm * lerpf(driver ? 0.66f : 0.50f, gentle ? 0.58f : 0.90f, driver ? std::max(thrSmooth, thr) : thrSmooth) || (rpm() > def.maxRpm * 0.97f && revs(g) > def.maxRpm * 0.62f))) { g++; shiftWait = 0.45f; }
            else if (g > 1 && revs(g - 1) < def.maxRpm * lerpf(0.36f, gentle ? 0.40f : 0.56f, thrSmooth)) { g--; shiftWait = 0.25f; }
        }
        if (thr < 0.01f && road < 1.5f) g = 1;
    }
    if (g != gearNow) { shiftTime = gearNow > 0 && g > 0 ? 0.2f : 0.f; gearNow = g; }
    shiftTime = std::max(0.f, shiftTime - dt);
    float clutch = shiftTime > 0.08f ? 0.f : 1.f - shiftTime / 0.16f;
    clutch *= saturate(0.3f + road / 5.f);
    if (thr < 0.01f && road < 2.5f) clutch = 0; // standing still: no creep
    t.Set(gearNow, clutch);
    // Ordinary traffic is pushed along directly and its wheels roll free: the library's clutch snatches at every change
    // and leaves the lights in a cloud of smoke. The engine turns at the road's pace, for its sound.
    eased = gentle && gearNow > 0 && forwardIn >= 0;
    if (eased) {
        t.Set(gearNow, 0.f);
        c->GetEngine().SetCurrentRPM(clampf(std::max(revs(gearNow), def.maxRpm * (0.18f + 0.2f * thr)), 900.f, def.maxRpm));
    }

    // Everybody else is driven by the engine, but not through the library's clutch and the spin of the wheels: at sixty steps a
    // second a tyre that pulls at all looks to it like a tyre that skids, and after braking the revs climb from idle first. The
    // engine turns with the road and its pull goes in at the tyres (drive()). Only a car with power to spare is let loose.
    if (!eased && gearNow != 0 && !handbrakeOn) {
        const float ratio = gearNow > 0 ? t.mGearRatios[gearNow - 1] : 3.2f, turning = road / def.wheelRadius * 9.55f * finalDrive * ratio;
        const float at = clampf(std::max(turning, def.maxRpm * (0.16f + 0.26f * thr)), 900.f, def.maxRpm);
        enginePull = turning > def.maxRpm * 1.02f ? 0.f : def.torque * pullAt(def.engine, at / def.maxRpm) * ratio * finalDrive / def.wheelRadius * (shiftTime > 0.08f ? 0.f : 1.f - shiftTime / 0.16f);
        if (def.ev) enginePull = motorPull(def, road); else if (def.hybrid) enginePull += motorPull(def, road) * 0.85f;
        t.Set(gearNow, 0.f);
        c->GetEngine().SetCurrentRPM(clampf(at + treadSpin / def.wheelRadius * 9.55f * finalDrive * ratio, 900.f, def.maxRpm));
        direct = true;
    } else direct = false;

    // for the ears and the dial: a flare pulling away, then up with the road, and beyond it only while the tyres spin
    float r = rpm(), wheel = gearNow == 0 ? 0.f : road / def.wheelRadius * 9.55f * finalDrive * (gearNow > 0 ? t.mGearRatios[gearNow - 1] : 3.2f);
    float want = std::max(wheel, std::min(r, thr > 0.01f ? def.maxRpm * (0.26f + 0.24f * thr) : 900.f));
    want += std::max(0.f, r - want) * 0.55f * saturate(tireSlip() / 0.6f);
    if (r < 50.f) want = 0;
    if (def.ev) want = wheel + treadSpin * 400.f;
    if (def.hybrid) { // the engine sleeps in town, until more is asked than the motor has, and stays on for a while once woken
        const float has = motorPull(def, road), asked = thr * (eased ? def.mass * 2.2f : std::max(enginePull, 1.f));
        const bool needs = road > (engineOn ? 11.f : 14.f) || asked > has * (engineOn ? 1.2f : 1.8f);
        if (needs) { engineOn = true; engineHold = 2.5f; } else if ((engineHold -= dt) <= 0) engineOn = false;
        if (!engineOn) want = 0;
    }
    revsShown += (std::min(want, def.maxRpm) - revsShown) * expDecay(16.f, dt);
}

// The most the front wheels turn at this speed: what the tyres can use and no more. Past that a car just ploughs on.
float Vehicle::steerLimit() const {
    float v = std::max(std::fabs(forwardSpeed()), 1.f);
    float useful = std::atan(def.wheelbase * def.grip * biteAt(v) * gripScale * 9.81f / (v * v)) + lerpf(0.135f, 0.085f, saturate((v - 14.f) / 24.f)); // a little past the peak in town, hardly at speed
    return std::min(def.maxSteer, useful);
}

float Vehicle::steerFor(float wheelAngle) const { return clampf(wheelAngle / steerLimit(), -1.f, 1.f); }

void Vehicle::applyImpulse(vec3 impulse, vec3 at) {
    phys.bodies().AddImpulse(body, toJ(impulse), toJR(at));
    if (glm::length(impulse) > def.mass * 4.f) tumble = 2.5f; // a blast may flip it: let it
}

void Vehicle::prePhysics(float dt) {
    if (def.plane >= 0) { flyStep(dt); return; }
    auto& bi = phys.bodies();
    if (wrecked) { input = {}; input.handbrake = true; steerSmoothed = 0; }
    if (held > 0) { held -= dt; if (held > 0) { braking = input.brake > 0.05f; appliedThrottle = 0; appliedReverse = handbrakeOn = false; pedal = 0; static_cast<WheeledVehicleController*>(constraint->GetController())->SetDriverInput(0, 0, 0, 0); return; } }
    vec3 v = velocity();
    float fwdSpeed = forwardSpeed();
    float spd = glm::length(v);
    float forwardIn = 0, brakeIn = 0;
    if (input.throttle > 0.02f) {
        if (fwdSpeed < -1.f) brakeIn = input.throttle; else forwardIn = input.throttle;
    }
    if (input.brake > 0.02f) {
        float pedal = playerDriving ? std::pow(input.brake, raceBrakes < 1.f ? 0.8f : 0.55f) : input.brake; // half the trigger is already a firm stop
        if (fwdSpeed > 1.f) { brakeIn = std::max(brakeIn, pedal); stopHold = 0.28f; }
        else if (playerDriving && stopHold > 0) { stopHold -= dt; brakeIn = 1.f; } // come to rest first, then reverse
        else forwardIn = -input.brake;
    }
    braking = brakeIn > 0.05f || (input.brake > 0.05f && fwdSpeed > 0.5f);
    appliedThrottle = std::fabs(forwardIn);
    appliedReverse = forwardIn < -0.02f;
    handbrakeOn = input.handbrake;
    int grounded = 0;
    for (int i = 0; i < 4; i++) grounded += constraint->GetWheel(i)->HasContact() ? 1 : 0;

    // slide angle: where it is going against where it points, + = travelling to the right of the nose
    vec3 rightDir = curRot * vec3(-1, 0, 0);
    float side = glm::dot(v, rightDir);
    float slide = spd > 3.f && fwdSpeed > -0.5f * spd ? std::atan2(side, fwdSpeed) : 0.f;
    // hold on to "this is a deliberate slide" for a moment after the handbrake, or while the power keeps the tail out
    const bool tailPower = def.drive == "rwd" || (def.drive == "awd" && def.frontShare < 0.5f);
    {
        const float was = std::atan2(lastVel.x, lastVel.z), now = std::atan2(v.x, v.z); pathRate += ((spd > 4.f && glm::length(lastVel) > 4.f ? clampf(wrapAngle(now - was) * 60.f, -3.f, 3.f) : 0.f) - pathRate) * expDecay(9.f, dt);
        // Begun by the handbrake with the wheel turned, and by nothing else: what the power does to the tail is up to the tires.
        const bool eager = def.style == "sports" || def.style == "muscle" || def.tailGrip < 0.76f || (def.esc && esc < 2); // holds a slide on the throttle once it is in one
        const bool steered = std::fabs(steerSmoothed) > 0.25f || std::fabs(slide) > 0.12f;
        if (playerDriving && !gentle && grounded >= 3 && spd > 6.5f && input.handbrake && steered) driftHold = tailPower && eager ? 1.5f : 0.7f;
        else if (driftHold > 0 && tailPower && eager && forwardIn > 0.45f && std::fabs(slide) > 0.14f && spd > 5.f) driftHold = std::max(driftHold, 0.6f); // kept alive by the throttle
        else driftHold = std::max(0.f, driftHold - dt * (forwardIn < 0.15f && !input.handbrake ? 5.f : 1.f));
        // The wheel is the driver's. Held against the slide he wants out of it: the electronics' hold on the angle ends there and then.
        const float against = std::fabs(slide) > 0.08f ? steerSmoothed * (slide > 0 ? 1.f : -1.f) : 0.f; // the nose is to the left of the way it goes when slide > 0; + = steering back to the right
        driftOut = against > 0.55f && !input.handbrake ? driftOut + dt : 0.f;
        if (driftOut > 0.10f) { driftHold = 0; drift = std::max(0.f, drift - dt * 6.f); }
        if (brakeIn > 0.4f || spd < 4.f) driftHold = 0;
    }
    if (driftHold > 0 && !input.handbrake) drift = std::min(1.f, drift + dt * 3.2f);
    else if (input.handbrake && spd > 4.f) drift = 1.f;
    else if (drift > 0 && input.throttle > 0.4f && std::fabs(slide) > 0.12f) drift = std::max(0.f, drift - dt * 0.35f);
    else drift = std::max(0.f, drift - dt * 1.6f);

    bite = biteAt(spd); brakeTurn = lerpf(0.98f, 0.88f, saturate((spd - 16.f) / 12.f)); // read by the tyres while the step has the bodies locked
    float limit = steerLimit();
    if (input.handbrake) limit = std::max(limit, std::min(def.maxSteer, 0.42f));
    float angle = steerSmoothed * limit; // + = right
    // In a slide the wheels turn toward where the car is going, as hands on a wheel would let them. Steering into it adds to that.
    if (std::fabs(slide) > 0.05f && grounded >= 2) {
        float over = slide - 0.05f * (slide > 0 ? 1.f : -1.f);
        angle += over * (input.handbrake ? 0.15f : driftHold > 0 ? 0.85f : playerDriving ? 0.60f : 0.75f); // more of it while he drifts: the wheels hold the slide, the stick shapes it
    }
    if (dry && forwardIn > 0) forwardIn *= 0.35f * saturate(1.f - (spd - 5.f) / 3.f);
    if (dmg) { angle += dmg->steerPull * saturate(spd / 6.f); 
        if (const float w = dmg->engineWear; w > 0.08f && forwardIn != 0) { // the engine goes on its own account: weak, then coughing, then not at all
            forwardIn *= w >= 0.985f ? 0.f : 1.f - 0.72f * smoothstepf(0.08f, 0.9f, w);
            if (w > 0.5f) { cough += 1.f / 60.f; const float gap = lerpf(2.6f, 0.75f, saturate((w - 0.5f) / 0.45f)); if (std::fmod(cough, gap) < lerpf(0.14f, 0.34f, w)) forwardIn = 0; }
            if (w > 0.6f) forwardIn *= 1.f - 0.75f * saturate((spd - lerpf(24.f, 7.f, saturate((w - 0.6f) / 0.3f))) / 4.f); // and it won't rev out
        }
    } // a crash leaves its mark
    angle = clampf(angle, -def.maxSteer, def.maxSteer);
    auto* c = static_cast<WheeledVehicleController*>(constraint->GetController());
    shiftGears(forwardIn, dt);
    // Traction help: no more pull than the driven tyres can put down, going by the weight on them right now. Tame cars
    // stay just inside it; the muscle car is let well past, so it can light up its rear tyres.
    if (direct) drive(forwardIn); else { treadSpin = 0; for (float& u : driveUse) u = 0; }
    if (forwardIn != 0 && !direct) {
        float load = 0;
        for (int i = 0; i < 4; i++)
            if (!((def.drive == "fwd" && i >= 2) || (def.drive == "rwd" && i < 2)) && constraint->GetWheel(i)->HasContact())
                load += constraint->GetWheel(i)->GetSuspensionLambda() / std::max(dt, 1e-4f);
        float most = std::max(load, def.mass * 1.5f) * def.grip * gripScale * lerpf(1.7f, 0.98f, saturate((def.tailGrip - 0.58f) / 0.24f));
        float ratio = std::fabs(c->GetTransmission().GetCurrentRatio()) * finalDrive;
        float pull = def.torque * ratio / def.wheelRadius * std::fabs(forwardIn);
        if (pull > most) forwardIn *= most / pull;
    }
    // Jolt: positive "right" input steers to the right
    pedal = brakeIn;
    { // At the limit the anti-lock lets go and grabs again a dozen times a second. From speed the air helps, and presses the car down.
        const bool chatter = playerDriving && brakeIn > 0.80f && fwdSpeed > 5.f && !input.handbrake; absPhase += dt; absWork += ((chatter ? 1.f : 0.f) - absWork) * expDecay(12.f, dt);
        brakeFeel = (1.f + 0.07f * absWork * std::sin(absPhase * 2.f * PI * 12.f)) * (1.f + 0.14f * saturate((spd - 24.f) / 26.f));
        tailLoose = driftHold > 0 && !input.handbrake ? 1.f - 0.20f * drift * smoothstepf(0.17f, 0.42f, std::fabs(slide)) : 1.f; // lets go gradually past ten degrees
    }
    if (eased && grounded >= 2) {
        float power = topPower(def);
        float pull = std::min({3.4f, def.grip * gripScale * 3.4f, 0.8f * power / (def.mass * std::max(spd, 3.f))});
        bi.AddForce(body, toJ(curRot * vec3(0, 0, 1) * (def.mass * pull * std::fabs(appliedThrottle) * (shiftTime > 0 ? 0.3f : 1.f))));
        bi.ActivateBody(body);
    }
    c->SetDriverInput(forwardIn, angle / def.maxSteer, brakeIn, input.handbrake ? 1.f : 0.f);
    if (occupied && (forwardIn != 0 || std::fabs(steerSmoothed) > 0.01f || brakeIn > 0 || input.handbrake)) bi.ActivateBody(body);

    // Stability help: the tyres do the turning, this only takes the sharp edges off. It damps the yaw toward what the
    // front wheels ask for, and past a certain slide angle holds the tail so a slide is caught instead of a spin.
    if (occupied && grounded >= 3 && spd > 3.f) {
        float w = bi.GetAngularVelocity(body).GetY();       // + = turning left
        float Iyaw = def.mass * (def.size.z * def.size.z + def.size.x * def.size.x) / 12.f;
        float cap = def.grip * bite * gripScale * 9.81f / std::max(spd, 4.f);
        float want = clampf(-fwdSpeed * std::tan(steerSmoothed * limit) / def.wheelbase, -cap, cap);
        float acc = (want - w) * lerpf(def.stability * lerpf(3.2f, 4.f, saturate((spd - 12.f) / 25.f)), 0.35f, drift);
        if (playerDriving && !input.handbrake)
            acc *= driver_assist::yawAssist(steerSmoothed, slide);
        // The front tyres have to swing the weight round by themselves: helping with that is what makes a car turn as if it had
        // none. The help is for bringing it back, once it turns more than it was asked to.
        static const float into = getenv("BK_TURNIN") ? (float)atof(getenv("BK_TURNIN")) : 0.30f;
        if (playerDriving && !input.handbrake && want * w >= 0 && std::fabs(want) > std::fabs(w)) acc *= into;
        if (input.handbrake) acc = (-steerSmoothed * 2.1f * saturate((spd - 3.f) / 7.f) * (std::fabs(steerSmoothed) > 0.92f ? 1.f : 0.72f) - w) * 2.2f; // swings round at a steady rate; all the way over for a U-turn
        const int help = !playerDriving ? 2 : def.esc ? esc : 0;
        float hold = input.handbrake ? 1.35f : lerpf(help == 2 ? def.escThreshold : help == 1 ? def.escThreshold * 1.8f : 0.42f, 0.7f, drift); // slide angle allowed before the tail is held
        if (help == 0 && !input.handbrake && w * (w - want) > 0) acc *= 0.6f; // on his own, but for what a pair of hands would do anyway
        else if (help && playerDriving && !input.handbrake && w * (w - want) > 0) acc *= 0.75f; // the brakes do the rest
        if (driftHold > 0 && !input.handbrake) { // ---- a drift: the angle goes by the wheel and the throttle, and the car holds it
            const float dir = std::fabs(slide) > 0.09f ? (slide > 0 ? 1.f : -1.f) : (steerSmoothed > 0 ? -1.f : 1.f), inward = clampf(-steerSmoothed * dir, -1.f, 1.f), gas = saturate((forwardIn - 0.15f) / 0.6f);
            const float angle_ = dir * (tailPower ? lerpf(0.05f, 0.46f + 0.19f * inward, gas) : 0.16f * gas) * saturate((spd - 4.f) / 5.f); // 15 degrees with the wheel against it, 34 with the wheel into it
            const float free = clampf(((angle_ - slide) * 7.5f + pathRate - w) * 9.f, -14.f, 14.f); // nose turns left: the slide grows
            acc = lerpf(acc, free, saturate(drift * 1.6f)); hold = 0.75f;
        }
        steady(w, want, slide, hold, grounded); tailHeld = help && playerDriving && !input.handbrake && driftHold <= 0 ? saturate((std::fabs(slide) - hold) / 0.20f) : 0.f;
        float over = std::max(0.f, std::fabs(slide) - hold) * (slide > 0 ? 1.f : -1.f);
        acc += clampf(-over * (playerDriving && !input.handbrake && drift < 0.1f ? 9.f : 16.f), -7.f, 7.f);             // nose is left of the travel direction (slide > 0): turn it right
        bi.AddTorque(body, toJ(vec3(0, Iyaw * clampf(acc, -14.f, 14.f), 0)));
    }

    // Anti-tip: resist body roll while any wheel touches the ground (the moment a car starts to go over is
    // exactly when wheels lift, so this must not wait for three on the ground). Capped, and switched off for a
    // moment after big crashes and blasts so those can still roll a car.
    if (lastShove > 38.f) tumble = std::max(tumble, 1.5f);
    tumble = std::max(0.f, tumble - dt);
    vec3 upDir = curRot * vec3(0, 1, 0);
    if (grounded >= 1 && tumble <= 0 && !wrecked && upDir.y > 0.35f && bi.IsActive(body)) {
        vec3 fwdDir = curRot * vec3(0, 0, 1);
        vec3 flatRight = glm::normalize(glm::cross(vec3(0, 1, 0), fwdDir));
        float roll = std::asin(clampf(glm::dot(upDir, flatRight), -1.f, 1.f)); // + = leaning toward flatRight
        float Iroll = def.mass * (def.size.y * def.size.y + def.size.x * def.size.x) / 12.f;
        vec3 w = fromJ(bi.GetAngularVelocity(body));
        float rollRate = glm::dot(w, fwdDir);
        float excess = std::fabs(roll) > 0.14f ? roll - 0.14f * (roll > 0 ? 1.f : -1.f) : 0.f; // normal lean is left alone
        // A kerb under one side flings that side up. The springs of a real car swallow most of it: what is left of the swing, once
        // the body is already past its usual lean and still going over, dies out quickly.
        static const bool hard = getenv("BK_KERBHARD") != nullptr; // as it was before 0.34, to compare
        if (!hard && roll * rollRate < 0 && std::fabs(roll) > 0.05f && std::fabs(rollRate) > 0.5f) {
            const float keep = 0.5f + (std::fabs(rollRate) - 0.5f) * std::exp(-(grounded >= 3 ? 9.f : 20.f) * dt);
            w += fwdDir * ((rollRate > 0 ? keep : -keep) - rollRate); rollRate = glm::dot(w, fwdDir);
            bi.SetAngularVelocity(body, toJ(w));
        }
        // Two wheels in the air: the tyres still on the ground push the car over with all their grip, so it takes a firm hand
        // to hold it near the angle of the kerb it is on.
        const bool up = grounded <= 2 && !hard;
        const float gain = up ? 170.f : grounded >= 3 ? 40.f : 60.f, damp = up ? 15.f : 7.f, most = up ? 80.f : 45.f;
        // positive torque about +fwd swings +up toward -flatRight, i.e. reduces positive roll
        float rollTorque = clampf(Iroll * (gain * excess - (excess != 0.f ? damp : 0.6f) * rollRate), -Iroll * most, Iroll * most);
        bi.AddTorque(body, toJ(fwdDir * rollTorque));
    }
    // Lying on its side: tip it the rest of the way (back onto the wheels, or onto the roof if past 90 degrees).
    float angSpd = glm::length(fromJ(bi.GetAngularVelocity(body)));
    if (std::fabs(upDir.y) < 0.4f && spd < 1.5f && angSpd < 1.f) sideTimer += dt; else sideTimer = 0;
    if (sideTimer > 0.8f) {
        vec3 target = upDir.y >= -0.15f ? vec3(0, 1, 0) : vec3(0, -1, 0);
        vec3 axis = glm::cross(upDir, target);
        if (glm::length(axis) > 0.01f) {
            float Iroll = def.mass * (def.size.y * def.size.y + def.size.x * def.size.x) / 12.f;
            bi.ActivateBody(body);
            bi.AddTorque(body, toJ(glm::normalize(axis) * Iroll * 14.f));
        }
    }

    // Air drag (set so the engine runs out of push at the car's top speed), rolling resistance, a little downforce.
    if (spd > 0.5f && bi.IsActive(body)) {
        float power = topPower(def);
        float cd = power / (def.topSpeed * def.topSpeed * def.topSpeed) * 0.93f;
        vec3 drag = -v * (spd * cd * (1.f - 0.32f * draft));
        if (grounded && offRoad && def.style != "suv" && def.style != "pickup") drag -= v / spd * def.mass * 0.45f; // soft ground
        if (grounded) drag -= v / spd * def.mass * (0.13f + (appliedThrottle < 0.05f && spd > 2.f ? 0.55f + regen() : 0.f)); // and engine braking off the throttle
        if (def.locked && playerDriving && grounded == 4 && !offRoad) { // wound up against itself in a tight turn
            const float f = axle::scrub(centreLock, steerSmoothed * steerLimit(), spd, gripScale) * def.mass; const vec3 at = curPos + curRot * vec3(0, 0, def.wheelbase * 0.5f);
            bi.AddForce(body, toJ(curRot * vec3(0, 0, forwardSpeed() > 0 ? -f : f)), toJR(at));
        }
        if (def.drive == "fwd" && playerDriving) tuck = appliedThrottle > 0.35f ? 1.f : appliedThrottle > 0.05f || spd < 7.f ? 0.f : std::max(0.f, tuck - 1.f / 60.f / 1.1f); else tuck = 0;
        bi.AddForce(body, toJ(drag));
        // pressed onto the road by the air, more at the back: a fast car gets steadier the faster it goes
        if (grounded) bi.AddForce(body, toJ(vec3(0, -spd * spd * def.downforce * def.mass * 9.81f / 2500.f, 0)), toJR(curPos + curRot * vec3(0, 0, -0.10f * def.wheelbase)));
    }
    if (grounded >= 2 && spd > 0.01f && spd < 1.f && appliedThrottle < 0.02f && bi.IsActive(body)) bi.AddForce(body, toJ(vec3(v.x, 0, v.z) * (-3.5f * def.mass))); // the last of it: rolls to a stop, does not creep
    // Leaving the ground at speed: most of the pitching the ramp gave it is taken out, and the nose follows the path through the
    // air, so a jump comes down on its wheels. Not after a crash.
    if (!grounded && spd > 8.f && tumble <= 0 && !wrecked && upDir.y > 0.5f && bi.IsActive(body)) {
        vec3 w = glm::conjugate(curRot) * fromJ(bi.GetAngularVelocity(body));
        if (!flying) { w.x *= 0.35f; w.z *= 0.7f; }
        float rise = std::asin(clampf(v.y / spd, -1.f, 1.f)), nose = std::asin(clampf(forward().y, -1.f, 1.f));
        w.x += clampf((nose - rise * 0.7f) * 2.2f - w.x * 1.5f, -4.f, 4.f) * dt; // + pitches the nose down
        w.z -= w.z * 1.2f * dt;
        bi.SetAngularVelocity(body, toJ(curRot * w));
    }
    if (playerDriving) { // the read-outs: how far it slides however it got there, and all the electronics do about it
        const bool rolling = grounded >= 2 && spd > 4.f; const float over = std::fabs(input.handbrake || fwdSpeed > 0 ? slide : 0.f);
        showDrift.feed(rolling ? saturate((over - 0.07f) / 0.45f) : 0.f, dt); showEsc.feed(rolling ? std::max(escWork, tailHeld) : 0.f, dt);
        const float limit = 0.80f * clampf(gripScale * 0.25f * (wheelGrip[0] + wheelGrip[1] + wheelGrip[2] + wheelGrip[3]), 0.35f, 1.f); // on a slippery road it cuts in sooner
        showAbs.feed(rolling && !input.handbrake && fwdSpeed > 3.f && brakeIn > limit ? std::max(absWork, saturate((brakeIn - limit) / std::max(1.f - limit, 0.05f))) : 0.f, dt);
    }
    tailHeld = 0;
    flying = !grounded;
    if (!grounded && spd > 3.f && bi.IsActive(body)) bi.AddForce(body, toJ(vec3(0, -4.5f * def.mass, 0))); // no floating over crests
    // upside-down recovery, for the player's car only (and R / D-pad up any time); others stay on their roof
    if (playerDriving && upDir.y < 0.3f && spd < 2.f) upsideDownTimer += dt; else upsideDownTimer = 0;
    if (upsideDownTimer > 3.f) resetUpright();
}

void Vehicle::postPhysics() {
    prevPos = curPos; prevRot = curRot;
    RVec3 p; Quat q;
    phys.bodies().GetPositionAndRotation(body, p, q);
    curPos = vec3(p.GetX(), p.GetY(), p.GetZ());
    curRot = fromJ(q);
    vec3 v = velocity();
    lastImpact = glm::length(v - lastVel) * 60.f / 9.81f; // in g
    lastShove = glm::length(vec2(v.x - lastVel.x, v.z - lastVel.z)) * 60.f / 9.81f; // along the ground: a kerb throws a car up, a crash throws it aside
    blowNext = std::max(blowNext, lastImpact);
    { // A kerb met head on is a step a hand high: tyre and spring fold over it. Taken as a hard edge it throws the whole car up
      // instead. The speed upward that one step may add is held to what the road's own climb accounts for, ramps included.
        const vec3 up = curRot * vec3(0, 1, 0);
        climb += (clampf(v.y, -4.f, 9.f) - climb) * expDecay(9.f, 1.f / 60.f);
        const float gain = v.y - lastVel.y;
        if (def.plane < 0 && tumble <= 0 && !wrecked && up.y > 0.7f && lastShove < 25.f && gain > 0.30f && lastVel.y > -2.2f) kerbed = 0.30f;
        if (kerbed > 0) {
            kerbed -= 1.f / 60.f;
            const float most = std::max(climb, lastVel.y) + 0.10f - 0.05f * axle::flex(def.wheelWidth, def.tyreProfile); // low walls pass more of it on
            if (v.y > most && v.y > 0.45f) { v.y = std::max(most, 0.45f); phys.bodies().SetLinearVelocity(body, toJ(v)); }
            vec3 w = glm::conjugate(curRot) * fromJ(phys.bodies().GetAngularVelocity(body));
            if (w.x < -0.55f) { w.x = -0.55f; phys.bodies().SetAngularVelocity(body, toJ(curRot * w)); } // and the nose
        }
    }
    { // the body rocks on its springs: nose down under the brakes and back again at the stop, leaning out of corners
        vec3 acc = glm::conjugate(curRot) * ((v - lastVel) * 60.f);
        float soft = clampf(std::pow(1.35f / def.suspFreq, 2.f), 0.4f, 1.25f) * (wrecked || def.plane >= 0 ? 0.f : 1.f);
        vec2 want = vec2(-clampf(acc.z, -17.f, 11.f) * (acc.z < 0 ? 0.0046f : 0.0034f), clampf(acc.x, -19.f, 19.f) * 0.0030f) * soft; // pitch (+ nose down), roll
        const float w = 2.f * PI * 1.25f, z = 0.30f, h = 1.f / 60.f;
        swayPrev = sway;
        swayRate += ((want - sway) * w * w - swayRate * 2.f * z * w) * h;
        sway = glm::clamp(sway + swayRate * h, vec2(-0.062f, -0.048f), vec2(0.082f, 0.048f));
    }
    lastVel = v;
    mat4 bodyInv = glm::inverse(glm::translate(mat4(1.f), curPos) * glm::mat4_cast(curRot));
    float maxSlip = 0, soundSlip = 0;
    for (int i = 0; i < 4; i++) {
        RMat44 wt = constraint->GetWheelWorldTransform(i, Vec3::sAxisY(), Vec3::sAxisX());
        mat4 m;
        for (int c = 0; c < 4; c++) {
            Vec4 col = wt.GetColumn4(c);
            m[c] = vec4(col.GetX(), col.GetY(), col.GetZ(), col.GetW());
        }
        wheelLocal[i] = bodyInv * m;
        auto* w = static_cast<WheelWV*>(constraint->GetWheel(i));
        if (pedal > 0 && !(handbrakeOn && i >= 2) && w->HasContact()) // the library stops a braked wheel dead; anti-lock brakes keep it turning, a little behind the road
            w->SetAngularVelocity(forwardSpeed() / def.wheelRadius * (1.f - 0.15f * pedal * pedal));
        else if (direct && drives(i)) w->SetAngularVelocity((forwardSpeed() + (appliedReverse ? -treadSpin : treadSpin)) / def.wheelRadius);
        WheelState& ws = wheels[i];
        ws.contact = w->HasContact();
        float len = w->GetSuspensionLength();
        if (ws.contact) thumpNext = std::max(thumpNext, saturate(((wheelLen[i] - len) * 60.f - 1.1f) / 2.2f));
        wheelLen[i] = len;
        ws.slide = 0;
        if (ws.contact) {
            RVec3 cp = w->GetContactPosition(); ws.point = vec3(cp.GetX(), cp.GetY(), cp.GetZ()); ws.normal = fromJ(w->GetContactNormal());
            vec3 pv = fromJ(phys.bodies().GetPointVelocity(body, cp));
            float along = glm::dot(pv, fromJ(w->GetContactLongitudinal())), across = glm::dot(pv, fromJ(w->GetContactLateral()));
            float spin = w->GetAngularVelocity() * def.wheelRadius - along;       // tread speed over the road
            // m/s of rubber dragged across the road, less what a rolling tyre does anyway
            float scrub = std::sqrt(spin * spin + across * across) - 1.2f - 0.1f * glm::length(pv);
            ws.slide = saturate(scrub / 4.f);
            { const float want = saturate((scrub - 2.5f) / 8.f); ws.heat += (want - ws.heat) * expDecay(want > ws.heat ? 1.5f : 2.6f, 1.f / 60.f); }
            float noise = street_motion::tireNoise(spin, across, glm::length(pv), pedal, handbrakeOn && i >= 2);
            soundSlip += noise * 0.25f;
            maxSlip = std::max(maxSlip, noise);
        }

    }
    grip4 = 0; for (int i = 0; i < 4; i++) grip4 += wheels[i].contact ? 0.25f : 0.f;
    slip = 0.55f * soundSlip + 0.45f * maxSlip;
}

void Vehicle::resetUpright() {
    float yaw = std::atan2(forward().x, forward().z);
    quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
    phys.bodies().SetPositionAndRotation(body, toJR(curPos + vec3(0, 1.2f, 0)), toJ(q), EActivation::Activate);
    phys.bodies().SetLinearAndAngularVelocity(body, Vec3::sZero(), Vec3::sZero());
    upsideDownTimer = 0;
}

void Vehicle::place(vec3 pos, float yaw) {
    quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
    vec3 at = pos + vec3(0, def.clearance + bodyHalfH + 0.05f, 0);
    phys.bodies().SetPositionAndRotation(body, toJR(at), toJ(q), EActivation::Activate);
    phys.bodies().SetLinearAndAngularVelocity(body, Vec3::sZero(), Vec3::sZero());
    curPos = prevPos = at; curRot = prevRot = q; lastVel = vec3(0); lastImpact = blowNext = 0; sway = swayPrev = swayRate = vec2(0);
}

void Vehicle::glide(vec3 vel, float turn) {
    held = 0.06f;
    auto& bi = phys.bodies(); bi.ActivateBody(body);
    vec3 v = velocity(), w = fromJ(bi.GetAngularVelocity(body));
    bi.SetLinearAndAngularVelocity(body, toJ(vec3(vel.x, std::min(v.y, 0.5f), vel.z)), toJ(vec3(w.x * 0.8f, turn, w.z * 0.8f)));
    for (int i = 0; i < 4; i++) static_cast<WheelWV*>(constraint->GetWheel(i))->SetAngularVelocity(glm::dot(vel, forward()) / def.wheelRadius);
}

vec3 Vehicle::doorPosition(int side) const { if (def.plane >= 0) return planeDoor(side); return curPos + curRot * vec3((side ? -1.f : 1.f) * (def.size.x * 0.5f + 0.9f), -bodyHalfH, 0.2f); }

InstanceData makeInstance(const mat4& m, dvec3 cam) {
    InstanceData d;
    vec3 t = vec3(dvec3(vec3(m[3])) - cam);
    d.row0 = vec4(m[0][0], m[1][0], m[2][0], t.x);
    d.row1 = vec4(m[0][1], m[1][1], m[2][1], t.y);
    d.row2 = vec4(m[0][2], m[1][2], m[2][2], t.z);
    return d;
}

mat4 Vehicle::bodyMatrix(float a) const {
    vec2 s = glm::mix(swayPrev, sway, a);
    for (int i = 0; i < 4; i++) if (flats >> i & 1) { s.x += i < 2 ? 0.011f : -0.011f; s.y += wheelLocal[i][3].x > 0 ? -0.016f : 0.016f; } // down on the flat corner
    vec3 pivot(0, -bodyHalfH * 0.6f, 0);
    return glm::translate(mat4(1.f), interpPosition(a)) * glm::mat4_cast(interpRotation(a)) * glm::translate(mat4(1.f), pivot) *
           glm::mat4_cast(glm::angleAxis(s.x, vec3(1, 0, 0)) * glm::angleAxis(s.y, vec3(0, 0, 1))) * glm::translate(mat4(1.f), -pivot);
}

static mat4 doorSwing(const VehicleDef& def, int k, float open) {
    vec3 h = def.nearSource->door[k].hinge;
    float a = open * 1.13f * (k ? 1.f : -1.f);
    return glm::translate(mat4(1.f), h) * glm::mat4_cast(glm::angleAxis(a, vec3(0, 1, 0))) * glm::translate(mat4(1.f), -h);
}

bool Vehicle::swingDoors(float dt) {
    bool shut = false;
    for (int k = 0; k < 2; k++) {
        float want = wrecked || std::fabs(forwardSpeed()) > 4.f ? 0.f : doorWant[k];
        if (want == 0.f) doorWant[k] = 0.f;
        if (flung[k] > 0) { flung[k] -= dt; want = wrecked ? 0.f : 0.85f; }
        if (static const char* hold = getenv("BK_OPEN"); hold && playerDriving && fromJ(phys.bodies().GetLinearVelocity(body)).y > -9.f) want = (float)atof(hold); // debug: stand open this far
        float was = doorAt[k], v = want > was ? (flung[k] > 0 ? 6.f : 3.4f) * (1.15f - was) : 3.0f; // pushed open and slowing at the stop, pulled shut
        doorAt[k] = want > was ? std::min(want, was + v * dt) : std::max(want, was - v * dt);
        if (was > 0 && doorAt[k] <= 0) shut = true;
        CollisionBox b; phys.setDoor(doorBody[k], openDoorBox(k, b) ? &b : nullptr);
    }
    return shut;
}

bool Vehicle::openDoorBox(int k, CollisionBox& out) const {
    if (doorAt[k & 1] < 0.3f || wrecked) return false;
    const auto& o = def.nearSource->door[k & 1]; const float len = std::fabs(o.hinge.z - o.z1), sill = -def.size.y * 0.5f + def.clearance;
    if (len < 0.3f) return false;
    const mat4 m = glm::translate(mat4(1.f), position()) * glm::mat4_cast(rotation()) * doorSwing(def, k & 1, doorAt[k & 1]);
    const float top = o.handleY + 0.06f;
    out.center = vec3(m * vec4((k & 1 ? -1.f : 1.f) * std::fabs(o.hinge.x), (top + sill) * 0.5f, (o.hinge.z + o.z1) * 0.5f, 1));
    out.half = vec3(0.06f, std::max(0.1f, (top - sill) * 0.5f), len * 0.5f); out.rot = glm::normalize(glm::quat_cast(m)); out.post = false;
    return true;
}

vec3 Vehicle::doorHandle(int k, float a) const {
    const auto& o = def.nearSource->door[k & 1];
    vec3 p((k & 1 ? -1.f : 1.f) * (std::fabs(o.hinge.x) + 0.03f), o.handleY, o.z1 + 0.16f);
    return vec3(bodyMatrix(a) * doorSwing(def, k & 1, doorAt[k & 1]) * vec4(p, 1));
}

// Rim colours, linear; the first leaves them as made.
static const vec3 GLOW[CarMods::GLOWS] = {vec3(0), vec3(0.75f, 0.80f, 1.f), vec3(1.f, 0.04f, 0.03f), vec3(0.03f, 0.18f, 1.f), vec3(0.03f, 1.f, 0.16f), vec3(0.55f, 0.05f, 1.f), vec3(1.f, 0.07f, 0.42f), vec3(1.f, 0.36f, 0.02f)};
static const vec3 RIMS[CarMods::RIM_COLOURS] = {vec3(0), vec3(0.010f), vec3(0.62f), vec3(0.42f, 0.27f, 0.07f), vec3(0.20f, 0.10f, 0.05f), vec3(0.42f, 0.015f, 0.012f), vec3(0.02f, 0.08f, 0.42f), vec3(0.07f, 0.075f, 0.085f)};

void Vehicle::render(Renderer& r, const VehicleLibrary& lib, dvec3 cam, float alpha, bool headlights, float time, bool inside) const {
    vec3 p = interpPosition(alpha);
    quat q = interpRotation(alpha);
    mat4 bodyM = bodyMatrix(alpha), chassis = glm::translate(mat4(1.f), p) * glm::mat4_cast(q);
    float dist = glm::length(vec3(dvec3(p) - cam));
    bool full = dist < r.quality.carDetail;
    InstanceData paintI = makeInstance(bodyM, cam);
    paintI.color = vec4(glm::pow(paint, vec3(2.2f)), 1);
    paintI.params.w = (inside ? 8.f : 0.f) + (wrecked ? 16.f : 0.f) + 1024.f + (float)(livery * 2048u);     // 1024: part of a vehicle; seen from the driver's seat: don't fade what is close to the eye
    r.mover(this);
    if (dmg && dist < 120.f) dmg->update(r, bendBudget);
    bool bent_ = dmg && dmg->ready();
    GpuMesh *farP = bent_ ? dmg->mesh(3) : def.farPaint, *farT = bent_ ? dmg->mesh(4) : def.farTrim;
    // with a door open, the body and the two doors are drawn as separate stretches of the same meshes
    bool apart = full && (doorAt[0] > 0 || doorAt[1] > 0);
    auto pieces = [&](int slot, const GpuMesh* m, int layer, InstanceData inst, bool trans) {
        if (!m) return;
        if (!doors) doors = std::make_unique<DoorViews>();
        const CarMeshes& c = *def.nearSource;
        uint32_t cut[6], total = m->indexCount; int n; bool swung[5];
        if (layer < 0) { // glass: the door windows are in the middle
            auto &a = c.panes[c.door[0].pane], &b = c.panes[c.door[1].pane];
            uint32_t q[6] = {0, a.i0, a.i1, b.i0, b.i1, total}; std::copy(q, q + 6, cut); n = 5;
            bool w[5] = {false, true, false, true, false}; std::copy(w, w + 5, swung);
        } else {
            uint32_t q[4] = {layer == 1 && mods.spoiler ? c.wingEnd : 0u, c.door[0].first[layer], c.door[1].first[layer], total}; std::copy(q, q + 4, cut); n = 3;
            bool w[5] = {false, true, true, false, false}; std::copy(w, w + 5, swung);
        }
        for (int i = 0, k = 0; i < n; i++) {
            InstanceData ii = inst;
            if (swung[i]) { InstanceData t = makeInstance(bodyM * doorSwing(def, k, doorAt[k]), cam); ii.row0 = t.row0; ii.row1 = t.row1; ii.row2 = t.row2; k++; }
            if (cut[i + 1] <= cut[i]) continue;
            GpuMesh& v = doors->m[slot][i]; v = *m; v.firstIndex = cut[i]; v.indexCount = cut[i + 1] - cut[i];
            if (trans) r.drawTrans(&v, ii); else r.draw(&v, ii, false);
        }
    };
    if (apart) pieces(0, bent_ ? dmg->mesh(0) : def.paintMesh, 0, paintI, false);
    else r.draw(full ? bent_ ? dmg->mesh(0) : def.paintMesh : farP, paintI, false);
    r.drawShadow(farP, paintI); // the simple model is plenty for a shadow
    if (mods.spoiler && def.farWingEnd && farT) { if (!doors) doors = std::make_unique<DoorViews>(); GpuMesh& v = doors->bareFar; v = *farT; v.firstIndex = def.farWingEnd; v.indexCount -= def.farWingEnd; r.drawShadow(&v, paintI); }
    else r.drawShadow(farT, paintI);
    InstanceData trimI = makeInstance(bodyM, cam);
    // lamps: x brake/tail, z headlights, w bits: 1 reversing, 2 left and 4 right indicator (lit half of the time)
    bool blink = std::fmod(time * 1.45f + (float)((uintptr_t)this >> 6 & 15) / 16.f, 1.f) < 0.5f;
    int w = (appliedReverse && occupied ? 1 : 0) + (blink && (signal > 0 || hazard) ? 2 : 0) + (blink && (signal < 0 || hazard) ? 4 : 0) + (inside ? 8 : 0);
    trimI.params = wrecked ? vec4(0) : vec4((braking || regen() > 0.8f) && occupied ? 1.f : headlights ? 0.3f : 0.03f, 0, headlights ? 1.f : 0.f, (float)(w | 1024));
    if (wrecked) trimI.color = vec4(vec3(0.12f), 1);
    const uint32_t skip = mods.spoiler ? full ? def.wingEnd : def.farWingEnd : 0; // another spoiler, or none: leave out the maker's
    if (apart) pieces(1, bent_ ? dmg->mesh(1) : def.trimMesh, 1, trimI, false);
    else if (GpuMesh* m = full ? bent_ ? dmg->mesh(1) : def.trimMesh : farT; skip && m) { if (!doors) doors = std::make_unique<DoorViews>(); GpuMesh& v = doors->bare; v = *m; v.firstIndex = skip; v.indexCount = m->indexCount - skip; r.draw(&v, trimI, false); }
    else r.draw(m, trimI, false);
    if (mods.spoiler >= 2 && def.spoilerHalf > 0 && dist < r.quality.carDetail * 2.5f) {
        const mat4 at = bodyM * glm::translate(mat4(1.f), def.spoilerAt) * glm::scale(mat4(1.f), vec3(def.spoilerHalf, 1, 1));
        GpuMesh* const* m = &lib.spoiler[(mods.spoiler - 2) * 2];
        InstanceData i = makeInstance(at, cam); i.color = paintI.color; i.params.w = paintI.params.w; if (livery & 7u) i.params.w = 1024.f + (float)((livery & (3u << 9)) * 2048u) + (wrecked ? 16.f : 0.f); // stripes are for the body
        if (m[0]) { r.draw(m[0], i, false); r.drawShadow(m[0], i); }
        i.color = wrecked ? vec4(vec3(0.12f), 1) : vec4(1); if (m[1]) { r.draw(m[1], i, false); r.drawShadow(m[1], i); }
    }
    if (mods.glow && !wrecked && dist < 110.f) {
        const vec3 c = GLOW[mods.glow]; const float hx = def.size.x * 0.5f, hz = def.size.z * 0.5f, low = -(def.size.y - def.clearance) * 0.5f;
        if (full) for (float s : {-1.f, 1.f}) { InstanceData t = makeInstance(bodyM * glm::translate(mat4(1.f), vec3(s * (hx - 0.16f), low - 0.005f, 0)) * glm::scale(mat4(1.f), vec3(0.012f, 0.012f, def.wheelbase * 0.5f - def.wheelRadius - 0.1f)), cam); t.color = vec4(c, 1); r.draw(lib.glowTube, t, false); }
        if (wheels[0].contact || wheels[1].contact || wheels[2].contact || wheels[3].contact) {
            const float px = hx + 0.75f, pz = hz + 0.70f;
            InstanceData i = makeInstance(chassis * glm::translate(mat4(1.f), vec3(0, low - def.clearance + def.drop + 0.035f, 0)) * glm::scale(mat4(1.f), vec3(px, 1, pz)), cam);
            i.color = vec4(c, 1); i.params = vec4(1.1f, (hx - 0.25f) / px, (hz - 0.25f) / pz, 0); r.drawTrans(lib.glowPatch, i);
        }
    }
    if (full) { // the cabin: a plain one from the pavement across the road, the real one up close or once it is bent
        bool bent = bent_ && dmg->mesh(5), close = inside || dist < r.quality.carDetail * 0.26f;
        InstanceData ci = trimI; ci.params = vec4(0, 0, wrecked ? 0.f : cabin.bits(), inside ? 1032.f : 1024.f);
        GpuMesh* cab = bent ? dmg->mesh(5) : close ? def.fineMesh : def.cabinMesh;
        if (apart) pieces(2, cab, bent || close ? 3 : 2, ci, false); else r.draw(cab, ci, false);
        if (bent || close) {
            const CarMeshes& c = *def.nearSource;
            mat4 hub = bodyM * glm::translate(mat4(1.f), def.seat + vec3(0, 0.30f, 0.44f)) * glm::mat4_cast(glm::angleAxis(-1.12f, vec3(1, 0, 0)) * glm::angleAxis(-clampf(steerAmount(), -1.f, 1.f) * 0.75f, vec3(0, 1, 0)));
            InstanceData si = makeInstance(hub, cam); si.color = ci.color; si.params = ci.params;
            r.draw(def.steerMesh, si, false);
            if (def.screenMesh && screensOf && !wrecked && occupied && (this == screensOf || c.look == screensOf->def.nearSource->look)) r.draw(def.screenMesh, ci, false);
            if ((inside || dist < 6.f) && c.look < 3) { // the others have it all on the glass
                float turn[3] = {saturate(std::fabs(forwardSpeed()) * 2.237f / 160.f), !occupied ? 0.f : def.ev ? 0.28f + 0.70f * appliedThrottle - 0.26f * saturate(regen() / 1.15f) : saturate(revsShown / (def.maxRpm * 1.12f)), saturate(fuel)};
                static_cast<void>(turn[2]); if (def.ev) { static float shown = 0.28f; if (playerDriving) { shown += (turn[1] - shown) * 0.18f; turn[1] = shown; } }
                for (int k = 0; k < 2; k++) {
                    mat4 at(vec4(c.dialX, 0), vec4(c.dialU, 0), vec4(c.dialN, 0), vec4(c.dialAt[k], 1));
                    InstanceData ni = makeInstance(bodyM * at * glm::mat4_cast(glm::angleAxis(2.2f - 4.4f * turn[k], vec3(0, 0, 1))), cam); ni.params = ci.params; ni.color = ci.color;
                    r.draw(def.needleMesh, ni, false);
                }
                const mat4 dash(vec4(c.dialX, 0), vec4(c.dialU, 0), vec4(c.dialN, 0), vec4(c.dialAt[2], 1));
                { InstanceData ni = makeInstance(bodyM * dash * glm::translate(mat4(1.f), vec3(-0.0125f, lerpf(-0.0255f, 0.0215f, turn[2]), 0)) * glm::mat4_cast(glm::angleAxis(-PI * 0.5f, vec3(0, 0, 1))) * glm::scale(mat4(1.f), vec3(1.1f, 0.42f, 1.f)), cam); ni.params = ci.params; ni.color = ci.color; r.draw(def.needleMesh, ni, false); }
                if (playerDriving) { // the two lamps that matter, between the dials: the same rules as the icons on the screen
                    const mat4 mid(vec4(c.dialX, 0), vec4(c.dialU, 0), vec4(c.dialN, 0), vec4((c.dialAt[0] + c.dialAt[1]) * 0.5f, 1)); const float blink = std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 0.7) < 0.45 ? 1.f : 0.f;
                    auto lamp = [&](int mesh, float y, int level) { InstanceData li = makeInstance(bodyM * mid * glm::translate(mat4(1.f), vec3(0, y, 0)) * glm::scale(mat4(1.f), vec3(0.88f)), cam); const vec3 k = level > 1 ? vec3(1.f, 0.10f, 0.06f) : level ? vec3(1.f, 0.50f, 0.05f) : vec3(0.055f, 0.06f, 0.065f); li.color = vec4(k, 1); li.params = vec4(level > 1 ? 1.5f * blink : level ? 1.3f : 0.f, 0, 0, 1024.f); r.draw(lib.dashLamp[mesh], li, false); };
                    lamp(def.ev ? 1 : 0, 0.041f, fuelLevel()); lamp(2, 0.020f, engineLevel());
                }
            }
        }
    }
    InstanceData glassI = makeInstance(bodyM, cam);
    if (mods.tint) { static const float DARK[] = {1.f, 1.5f, 2.1f, 2.9f}; glassI.color = vec4(vec3(1.f / DARK[mods.tint]), inside ? 1.f + (DARK[mods.tint] - 1.f) * 0.3f : DARK[mods.tint]); }
    if (apart) { if (!wrecked) pieces(3, bent_ ? dmg->mesh(2) : def.glassMesh, -1, glassI, true); }
    else if (full && !wrecked) r.drawTrans(bent_ ? dmg->mesh(2) : def.glassMesh, glassI); // a burnt-out car has lost its windows
    if (load >= 0 && !wrecked && dist < r.quality.carDetail * 1.6f) {
        InstanceData li = makeInstance(bodyM * glm::translate(mat4(1.f), vec3(0, (def.size.y - def.clearance) * 0.5f - 0.012f, (def.cabinF + def.cabinR) * 0.5f - 0.1f)), cam);
        li.params.w = 1024.f; r.draw(lib.roofLoad[load], li, false); r.drawShadow(lib.roofLoad[load], li);
    }
    const int ws = wheelChoice >= 0 ? wheelChoice : def.wheelStyle, wall = wallLook();
    for (int i = 0; i < 4; i++) {
        mat4 wm = chassis * wheelLocal[i];
        if (dmg && dmg->bent[i] > 0) wm = wm * glm::mat4_cast(glm::angleAxis(dmg->bent[i] * (i & 1 ? 1.f : -1.f), glm::normalize(vec3(glm::inverse(mat3(wheelLocal[i])) * vec3(0, 0.45f, 0.9f)))));
        const bool down = flats >> i & 1; if (down) wm = glm::translate(mat4(1.f), -vec3(chassis[1]) * def.wheelRadius * 0.11f) * wm; // on what is left of the tyre
        wm = wm * glm::scale(mat4(1.f), down ? vec3(def.wheelRadius * 0.89f, def.wheelWidth * 1.10f, def.wheelRadius * 0.89f) : vec3(def.wheelRadius, def.wheelWidth, def.wheelRadius));
        InstanceData wi = makeInstance(wm, cam);
        if (wrecked) wi.color = vec4(vec3(0.2f), 1);
        else if (mods.rim) { wi.color = vec4(RIMS[mods.rim], 1); wi.params.w = 32.f; } // painted rims: see mesh.vert
        r.draw(lib.wheelMesh[ws][full ? 0 : 1][wall], wi, false);
        r.drawShadow(lib.wheelMesh[ws][1][wall], wi);
    }
    r.mover(nullptr);
}

std::string Vehicle::debugWheels() const {
    std::string out;
    char buf[160];
    RVec3 com = phys.bodies().GetCenterOfMassPosition(body);
    snprintf(buf, sizeof(buf), " com=%.3f above road", (float)com.GetY() - wheels[0].point.y);
    out = buf;
    for (int i = 0; i < 4; i++) {
        const Wheel* w = constraint->GetWheel(i);
        RMat44 wt = constraint->GetWheelWorldTransform(i, Vec3::sAxisY(), Vec3::sAxisX());
        snprintf(buf, sizeof(buf), " w%d[c=%d len=%.3f centerY=%.3f load=%.0f side=%.0f contactY=%.3f]", i, (int)w->HasContact(), w->GetSuspensionLength(),
                 (float)wt.GetTranslation().GetY(), w->GetSuspensionLambda() * 60.f, w->GetLateralLambda() * 60.f, w->HasContact() ? (float)w->GetContactPosition().GetY() : -99.f);
        out += buf;
    }
    return out;
}
