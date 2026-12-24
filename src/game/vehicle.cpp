#include "game/vehicle.h"
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <nlohmann/json.hpp>

using namespace JPH;

static vec3 parseHex(const std::string& s) {
    unsigned v = 0;
    sscanf(s.c_str() + (s[0] == '#' ? 1 : 0), "%x", &v);
    return rgb(v);
}

// ---------------------------------------------------------------- meshes
static void buildCarMeshes(const VehicleDef& d, MeshBuilder& paint, MeshBuilder& trim) {
    float W = d.size.x, L = d.size.z, Hb = d.size.y - d.clearance;
    float bh = Hb * 0.5f, y0 = -bh;
    const std::string& s = d.style;
    float belt = s == "sports" ? 0.55f : (s == "van" ? 0.5f : 0.5f);
    float yBelt = y0 + Hb * belt;
    vec3 white(1);
    MatParams P(MAT_PAINT);
    vec3 dark = rgb(0x18191b), chrome = rgb(0xb8bcc0), glass = rgb(0x1a2430);
    MatParams G(MAT_GLASS);
    auto lights = [&](float yl, float zFront, float zBack, float hw) {
        trim.addBox(vec3(-hw, yl, zFront), vec3(0.22f, 0.07f, 0.03f), rgb(0xfff4e0), MatParams(MAT_EMISSIVE, 4));
        trim.addBox(vec3(hw, yl, zFront), vec3(0.22f, 0.07f, 0.03f), rgb(0xfff4e0), MatParams(MAT_EMISSIVE, 4));
        trim.addBox(vec3(-hw, yl, zBack), vec3(0.2f, 0.07f, 0.03f), rgb(0xff1010), MatParams(MAT_EMISSIVE, 3));
        trim.addBox(vec3(hw, yl, zBack), vec3(0.2f, 0.07f, 0.03f), rgb(0xff1010), MatParams(MAT_EMISSIVE, 3));
    };
    if (s == "van") {
        paint.addBox(vec3(0, 0, -0.1f), vec3(W * 0.5f, bh, L * 0.5f - 0.1f), white, P, 0.f, true);
        paint.addPrism(vec3(0, yBelt - 0.2f, L * 0.5f - 0.2f), W * 0.5f, 0.1f, 0.01f, W * 0.5f, 0.1f, 0, white, P);
        trim.addQuad(vec3(-W * 0.48f, yBelt, L * 0.5f - 0.18f), vec3(W * 0.48f, yBelt, L * 0.5f - 0.18f),
                     vec3(W * 0.46f, bh - 0.15f, L * 0.5f - 0.5f), vec3(-W * 0.46f, bh - 0.15f, L * 0.5f - 0.5f), glass, G);
        for (float sx : {-1.f, 1.f})
            trim.addBox(vec3(sx * (W * 0.5f + 0.005f), yBelt + 0.35f, L * 0.5f - 1.0f), vec3(0.01f, 0.32f, 0.5f), glass, G);
        lights(y0 + 0.55f, L * 0.5f - 0.18f, -L * 0.5f + 0.0f, W * 0.36f);
        if (d.id == "swat") {
            // armoured van: light bar, ram bar, slab armour along the sides, rear doors
            float rY = bh + 0.06f, cz = -L * 0.04f;
            trim.addBox(vec3(-0.32f, rY, cz), vec3(0.3f, 0.07f, 0.13f), rgb(0x8a1018), MatParams(MAT_GLASS));
            trim.addBox(vec3(0.32f, rY, cz), vec3(0.3f, 0.07f, 0.13f), rgb(0x10307a), MatParams(MAT_GLASS));
            for (float yy : {0.25f, 0.6f}) trim.addBox(vec3(0, y0 + yy, L * 0.5f + 0.08f), vec3(W * 0.42f, 0.05f, 0.05f), rgb(0x50555c), MatParams(MAT_PAINT), 0.f, true);
            for (float sx : {-1.f, 1.f}) {
                trim.addBox(vec3(sx * (W * 0.5f + 0.012f), y0 + 0.5f, -L * 0.08f), vec3(0.02f, 0.3f, L * 0.36f), rgb(0x2a3038), MatParams(MAT_PAINT));
                trim.addBox(vec3(sx * (W * 0.5f + 0.012f), yBelt + 0.42f, -L * 0.16f), vec3(0.015f, 0.13f, L * 0.2f), rgb(0xe8ecf0), MatParams(MAT_PAINT)); // white stripe
            }
            trim.addBox(vec3(0, 0.05f, -L * 0.5f - 0.005f), vec3(0.02f, bh * 0.8f, 0.01f), rgb(0x0a0c0e), MatParams());
        }
    } else {
        // lower body with a tapered top edge
        paint.addPrism(vec3(0, y0, 0), W * 0.5f, L * 0.5f, yBelt - y0, W * 0.5f - 0.03f, L * 0.5f - 0.12f, 0, white, P);
        trim.addQuad(vec3(-W * 0.5f, y0, -L * 0.5f), vec3(W * 0.5f, y0, -L * 0.5f), vec3(W * 0.5f, y0, L * 0.5f), vec3(-W * 0.5f, y0, L * 0.5f),
                     rgb(0x1c1d20), MatParams()); // floor of the shell, facing down
        float cabLen = s == "sports" ? L * 0.36f : (s == "pickup" ? L * 0.3f : L * 0.46f);
        float cabZ = s == "pickup" ? L * 0.12f : (s == "sports" ? -L * 0.06f : -L * 0.04f);
        float roofY = bh - (s == "suv" ? 0.02f : 0.04f);
        float rake = s == "sports" ? 0.55f : (s == "suv" ? 0.25f : 0.4f);
        // glass greenhouse
        paint.addBox(vec3(0, roofY, cabZ - rake * 0.15f), vec3(W * 0.5f - 0.2f, 0.035f, cabLen * 0.5f - rake * 0.6f), white, P);
        trim.addPrism(vec3(0, yBelt, cabZ), W * 0.5f - 0.06f, cabLen * 0.5f, roofY - yBelt - 0.03f, W * 0.5f - 0.2f,
                      cabLen * 0.5f - rake * 0.6f, -rake * 0.15f, glass, G);
        // pillars (paint) at the corners of the greenhouse
        for (float sx : {-1.f, 1.f}) {
            trim.addBox(vec3(sx * (W * 0.5f - 0.12f), (yBelt + roofY) * 0.5f, cabZ), vec3(0.04f, (roofY - yBelt) * 0.5f, 0.05f), dark, MatParams(MAT_PAINT));
        }
        if (s == "pickup") {
            float bedZ0 = -L * 0.5f + 0.1f, bedZ1 = cabZ - cabLen * 0.5f - 0.1f;
            float bz = (bedZ0 + bedZ1) * 0.5f, bl = (bedZ1 - bedZ0) * 0.5f;
            paint.addBox(vec3(-W * 0.5f + 0.06f, yBelt + 0.22f, bz), vec3(0.06f, 0.22f, bl), white, P);
            paint.addBox(vec3(W * 0.5f - 0.06f, yBelt + 0.22f, bz), vec3(0.06f, 0.22f, bl), white, P);
            paint.addBox(vec3(0, yBelt + 0.22f, bedZ0 + 0.06f), vec3(W * 0.5f, 0.22f, 0.06f), white, P);
            trim.addBox(vec3(0, yBelt + 0.01f, bz), vec3(W * 0.5f - 0.1f, 0.01f, bl), dark, MatParams());
        }
        if (s == "sports") {
            trim.addBox(vec3(0, yBelt + 0.22f, -L * 0.5f + 0.25f), vec3(W * 0.45f, 0.03f, 0.16f), dark, MatParams(MAT_PAINT));
            for (float sx : {-0.6f, 0.6f}) trim.addBox(vec3(sx, yBelt + 0.1f, -L * 0.5f + 0.3f), vec3(0.04f, 0.1f, 0.05f), dark, MatParams());
        }
        if (s == "muscle") paint.addBox(vec3(0, yBelt + 0.05f, L * 0.28f), vec3(0.32f, 0.06f, 0.45f), white, P);
        if (s == "suv") for (float sx : {-1.f, 1.f}) trim.addBox(vec3(sx * (W * 0.5f - 0.35f), roofY + 0.07f, cabZ), vec3(0.03f, 0.03f, cabLen * 0.4f), chrome, MatParams(MAT_PAINT));
        if (s == "taxi") {
            trim.addBox(vec3(0, roofY + 0.14f, cabZ), vec3(0.32f, 0.11f, 0.14f), rgb(0xfff4c0), MatParams(MAT_EMISSIVE, 1));
        }
        if (s == "police") {
            // light bar lenses (unlit; the game flashes them during a pursuit)
            trim.addBox(vec3(-0.32f, roofY + 0.1f, cabZ), vec3(0.3f, 0.07f, 0.13f), rgb(0x8a1018), MatParams(MAT_GLASS));
            trim.addBox(vec3(0.32f, roofY + 0.1f, cabZ), vec3(0.3f, 0.07f, 0.13f), rgb(0x10307a), MatParams(MAT_GLASS));
            // black doors band
            for (float sx : {-1.f, 1.f})
                trim.addBox(vec3(sx * (W * 0.5f + 0.004f), (y0 + yBelt) * 0.5f + 0.05f, cabZ), vec3(0.005f, (yBelt - y0) * 0.35f, cabLen * 0.5f), rgb(0x101418), MatParams(MAT_PAINT));
        }
        lights(yBelt - 0.16f, L * 0.5f + 0.0f, -L * 0.5f + 0.0f, W * 0.34f);
    }
    // bumpers, grille, mirrors, undercarriage
    // Bumpers sit a little above the sill and are mid-grey, so the black tyres read separately from behind.
    vec3 bumper = rgb(0x5a5e64);
    trim.addBox(vec3(0, y0 + 0.2f, L * 0.5f + 0.04f), vec3(W * 0.48f, 0.11f, 0.07f), bumper, MatParams(MAT_PAINT), 0.f, true);
    trim.addBox(vec3(0, y0 + 0.2f, -L * 0.5f - 0.04f), vec3(W * 0.48f, 0.11f, 0.07f), bumper, MatParams(MAT_PAINT), 0.f, true);
    trim.addBox(vec3(0, yBelt - 0.3f, L * 0.5f + 0.005f), vec3(W * 0.22f, 0.1f, 0.01f), rgb(0x0c0c0c), MatParams(), 0.f, true);
    for (float sx : {-1.f, 1.f})
        trim.addBox(vec3(sx * (W * 0.5f + 0.08f), yBelt + 0.08f, L * 0.18f), vec3(0.08f, 0.06f, 0.04f), dark, MatParams(MAT_PAINT), 0.f, true);
    trim.addBox(vec3(0, y0 + 0.02f, 0), vec3(W * 0.45f, 0.02f, L * 0.45f), rgb(0x101010), MatParams(), 0.f, true);

    // Underbody: the body shell ends at the sill, ~clearance above the road. Fill the gap with the parts you
    // actually see under a car (floor pan, valances, side skirts, axles, tank, exhaust) so it never reads as a
    // floating shell, and looks like a chassis when the car is on its side or roof.
    float ground = y0 - d.clearance;           // road level at rest, in body space
    float panY = ground + std::max(0.14f, d.clearance * 0.45f);
    vec3 under = rgb(0x1c1d20), metal = rgb(0x3a3d42);
    float innerX = d.track * 0.5f - d.wheelWidth * 0.5f - 0.06f; // inside the wheels
    float axF = d.wheelbase * 0.5f, axR = -d.wheelbase * 0.5f, rW = d.wheelRadius;
    auto slab = [&](vec3 c, vec3 h, vec3 col, MatParams m = MatParams()) { if (h.y > 0.005f) trim.addBox(c, h, col, m, 0.f, true); };
    // floor pan / tunnel between the wheels, full length
    slab(vec3(0, (panY + y0) * 0.5f, 0), vec3(innerX, (y0 - panY) * 0.5f, L * 0.5f - 0.12f), under);
    // side skirts between the wheel arches, body colour
    float skirtZ = axF - rW - 0.08f, skirtY = ground + d.clearance * 0.55f;
    if (skirtZ > 0.2f)
        for (float sx : {-1.f, 1.f})
            paint.addBox(vec3(sx * (W * 0.5f - 0.05f), (skirtY + y0) * 0.5f, (axF + axR) * 0.5f), vec3(0.05f, (y0 - skirtY) * 0.5f, skirtZ), white, P, 0.f, true);
    // front and rear valances under the bumpers
    for (float sz : {-1.f, 1.f}) {
        float zEnd = sz * (L * 0.5f - 0.05f), zIn = sz * (std::fabs(sz > 0 ? axF : axR) + rW + 0.06f);
        float zc = (zEnd + zIn) * 0.5f, zh = std::fabs(zEnd - zIn) * 0.5f;
        if (zh > 0.05f) slab(vec3(0, (skirtY + y0) * 0.5f, zc), vec3(W * 0.5f - 0.06f, (y0 - skirtY) * 0.5f, zh), under);
    }
    // axles and diff
    for (float az : {axF, axR}) {
        trim.addBox(vec3(0, ground + rW, az), vec3(d.track * 0.5f - d.wheelWidth * 0.5f, 0.045f, 0.045f), metal, MatParams(MAT_PAINT), 0.f, true);
        trim.addBox(vec3(0, ground + rW, az), vec3(0.16f, 0.12f, 0.14f), metal, MatParams(MAT_PAINT), 0.f, true);
    }
    // fuel tank ahead of the rear axle, exhaust down the right side out the back
    slab(vec3(0, panY - 0.06f, axR + rW + 0.35f), vec3(innerX * 0.75f, 0.07f, 0.28f), rgb(0x2a2c30));
    float exX = -W * 0.28f;
    trim.addBox(vec3(exX, panY - 0.04f, -L * 0.1f), vec3(0.04f, 0.04f, L * 0.38f), metal, MatParams(MAT_PAINT), 0.f, true);
    trim.addBox(vec3(exX, panY - 0.04f, axR + 0.1f), vec3(0.1f, 0.07f, 0.25f), metal, MatParams(MAT_PAINT), 0.f, true); // muffler
    trim.addBox(vec3(exX, panY + 0.0f, -L * 0.5f - 0.04f), vec3(0.05f, 0.05f, 0.08f), rgb(0xa0a4a8), MatParams(MAT_PAINT), 0.f, true); // tip
}

static void buildWheelMesh(MeshBuilder& mb) {
    // unit wheel: radius 1, width 1, axle along Y
    mb.addCylinder(vec3(0, -0.5f, 0), 1.f, 1.f, 16, rgb(0x161616), MatParams(), -1, false);
    // Rims on both faces. Each disc must face outwards (+y / -y): an inward-facing disc gets back-face culled
    // and leaves a see-through hole in the wheel.
    auto disc = [&](float y, float side, float r, vec3 col, MatParams m) {
        uint32_t c = mb.vertex(vec3(0, y, 0), vec3(0, side, 0), col, {0, 0}, m);
        uint32_t first = (uint32_t)mb.verts.size();
        for (int i = 0; i < 16; i++) {
            float a = 2 * PI * i / 16;
            mb.vertex(vec3(std::cos(a) * r, y, std::sin(a) * r), vec3(0, side, 0), col, {0, 0}, m);
        }
        for (int i = 0; i < 16; i++) {
            uint32_t a = first + i, b = first + (i + 1) % 16;
            if (side > 0) mb.tri(c, b, a); else mb.tri(c, a, b);
        }
    };
    for (float s : {-1.f, 1.f}) {
        disc(s * 0.46f, s, 0.62f, rgb(0xb8bcc0), MatParams(MAT_PAINT));   // rim face, slightly recessed
        disc(s * 0.47f, s, 0.22f, rgb(0x55595e), MatParams(MAT_PAINT));   // hub
        // spokes
        for (int k = 0; k < 5; k++) {
            float a = 2 * PI * k / 5;
            mb.addOrientedBox(vec3(std::cos(a) * 0.4f, s * 0.47f, std::sin(a) * 0.4f), vec3(0.2f, 0.012f, 0.05f),
                              glm::mat3_cast(glm::angleAxis(-a, vec3(0, 1, 0))), rgb(0xd0d4d8), MatParams(MAT_PAINT));
        }
    }
    // inner barrel between rim and tyre wall so the recess is not hollow
    mb.addTube(vec3(0, 0.5f, 0), vec3(0, -0.5f, 0), 0.62f, 0.62f, 16, rgb(0x2a2a2a), MatParams()); // reversed axis → faces inwards
    // tyre side walls
    for (float s : {-1.f, 1.f}) {
        uint32_t first = (uint32_t)mb.verts.size();
        for (int i = 0; i < 16; i++) {
            float a = 2 * PI * i / 16;
            vec3 dir(std::cos(a), 0, std::sin(a));
            mb.vertex(vec3(dir.x, s * 0.5f, dir.z), vec3(0, s, 0), rgb(0x1c1c1c), {0, 0}, MatParams());
            mb.vertex(vec3(dir.x * 0.62f, s * 0.5f, dir.z * 0.62f), vec3(0, s, 0), rgb(0x1c1c1c), {0, 0}, MatParams());
        }
        for (int i = 0; i < 16; i++) {
            uint32_t a = first + i * 2, b = first + ((i + 1) % 16) * 2;
            if (s > 0) { mb.tri(a, b + 1, b); mb.tri(a, a + 1, b + 1); }
            else { mb.tri(a, b, b + 1); mb.tri(a, b + 1, a + 1); }
        }
    }
}

bool VehicleLibrary::loadDefs() {
    std::string text;
    if (!loadGameFile("data/vehicles.json", text)) { LOGE("Missing data/vehicles.json"); return false; }
    auto j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded()) { LOGE("vehicles.json parse error"); return false; }
    for (auto& v : j["vehicles"]) {
        VehicleDef d;
        d.id = v.value("id", "car"); d.name = v.value("name", d.id); d.style = v.value("style", "sedan");
        d.mass = v.value("mass", 1400.f);
        auto sz = v["size"]; d.size = vec3(sz[0], sz[1], sz[2]);
        d.clearance = v.value("clearance", 0.3f); d.wheelRadius = v.value("wheelRadius", 0.34f); d.wheelWidth = v.value("wheelWidth", 0.24f);
        d.wheelbase = v.value("wheelbase", 2.75f); d.track = v.value("track", 1.58f);
        d.torque = v.value("torque", 450.f); d.maxRpm = v.value("maxRpm", 6000.f); d.drive = v.value("drive", "fwd");
        d.maxSteer = v.value("maxSteer", 0.6f); d.suspFreq = v.value("suspFreq", 1.6f); d.grip = v.value("grip", 1.2f);
        d.comHeight = v.value("comHeight", 0.45f); d.comForward = v.value("comForward", 0.05f); d.suspDamp = v.value("suspDamp", 0.5f);
        d.antiRoll = v.value("antiRoll", 6.f); d.topSpeed = v.value("topSpeed", 50.f); d.rearGrip = v.value("rearGrip", 1.05f);
        d.tailGrip = v.value("tailGrip", 0.75f); d.stability = v.value("stability", 1.6f);
        d.weight = v.value("weight", 1);
        for (auto& c : v["colors"]) d.colors.push_back(parseHex(c.get<std::string>()));
        if (d.colors.empty()) d.colors.push_back(vec3(0.8f));
        defs.push_back(d);
    }
    LOGI("Loaded %zu vehicle types", defs.size());
    return !defs.empty();
}

bool VehicleLibrary::load(Renderer& r) {
    if (!loadDefs()) return false;
    for (auto& d : defs) {
        MeshBuilder p, t;
        buildCarMeshes(d, p, t);
        d.paintMesh = r.createMesh(p);
        d.trimMesh = r.createMesh(t);
    }
    MeshBuilder w; buildWheelMesh(w);
    wheelMesh = r.createMesh(w);
    return true;
}

void VehicleLibrary::destroy(Renderer& r) {
    for (auto& d : defs) { r.destroyMesh(d.paintMesh); r.destroyMesh(d.trimMesh); }
    r.destroyMesh(wheelMesh);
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

// ---------------------------------------------------------------- vehicle
Vehicle::Vehicle(Physics& p, const VehicleDef& d, vec3 pos, float yaw, vec3 col) : def(d), paint(col), phys(p) {
    float Hb = d.size.y - d.clearance;
    bodyHalfH = Hb * 0.5f;
    // Collision hull: full-width lower body, narrower cabin on top. A car can rest on its wheels or its roof but
    // not balanced on its side: the sloped cabin tips it one way or the other.
    float bx = d.size.x * 0.5f, bz = d.size.z * 0.5f;
    float cx = bx - (d.style == "van" ? 0.1f : 0.26f), cz = d.style == "van" ? bz - 0.15f : bz * 0.62f;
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
    quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
    vec3 start = pos + vec3(0, d.clearance + bodyHalfH + 0.05f, 0);
    BodyCreationSettings bcs(shape, toJR(start), toJ(q), EMotionType::Dynamic, Layers::MOVING);
    bcs.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia;
    bcs.mMassPropertiesOverride.mMass = d.mass;
    bcs.mFriction = 0.5f;
    bcs.mLinearDamping = 0.f; // air drag and rolling resistance are applied in prePhysics
    bcs.mAngularDamping = 0.15f;
    body = phys.bodies().CreateAndAddBody(bcs, EActivation::DontActivate);

    VehicleConstraintSettings vs;
    vs.mMaxPitchRollAngle = JPH_PI; // no limit: a car that goes over lands on its roof instead of hanging at 80 degrees
    float attachY = -bodyHalfH + d.wheelRadius + 0.1f;
    float restLen = d.clearance + 0.1f;                                   // wheel position when standing still
    float sag = 9.81f / std::pow(2.f * PI * d.suspFreq, 2.f);             // how far the car's weight squeezes the springs
    float fz = d.wheelbase * 0.5f, hx = d.track * 0.5f;
    // brakes: enough for the tyres' grip and a little over, most of it at the front
    float brakeTorque = d.mass * 9.81f * d.grip * (d.drive == "awd" ? 1.6f : 1.12f) * d.wheelRadius;
    vec3 wp[4] = {{hx, attachY, fz}, {-hx, attachY, fz}, {hx, attachY, -fz}, {-hx, attachY, -fz}};
    for (int i = 0; i < 4; i++) {
        WheelSettingsWV* w = new WheelSettingsWV;
        bool front = i < 2;
        w->mPosition = toJ(wp[i]);
        w->mRadius = d.wheelRadius; w->mWidth = d.wheelWidth;
        w->mSuspensionMinLength = std::max(0.05f, restLen - 0.13f);
        w->mSuspensionMaxLength = restLen + sag;
        w->mSuspensionSpring.mFrequency = d.suspFreq;
        w->mSuspensionSpring.mDamping = d.suspDamp;
        w->mMaxSteerAngle = front ? d.maxSteer : 0.f;
        w->mMaxHandBrakeTorque = front ? 0.f : 6000.f;
        w->mMaxBrakeTorque = brakeTorque * 0.5f * (front ? 0.64f : 0.36f);
        // Sideways grip builds with the slip angle, peaks, then falls away gently: past the peak the car is sliding.
        // The rear peaks sooner and holds a touch more, which keeps the car settled until it is provoked.
        float peak = front ? 7.0f : 5.5f, mu = d.grip * (front ? 1.f : d.rearGrip);
        w->mLateralFriction.Clear();
        w->mLateralFriction.AddPoint(0, 0); w->mLateralFriction.AddPoint(peak * 0.5f, 0.68f * mu); w->mLateralFriction.AddPoint(peak, mu);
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
    c->mTransmission.mMode = ETransmissionMode::Manual; // shiftGears() decides
    c->mTransmission.mClutchStrength = d.torque * 0.12f; // a firm bite: about 80 rpm of slip at full pull
    c->mTransmission.mGearRatios = {3.1f, 2.05f, 1.48f, 1.14f, 0.9f};
    c->mTransmission.mReverseGearRatios = {-3.2f};
    // final drive: top gear reaches the top speed a little before the engine runs out of revs
    finalDrive = (d.maxRpm * 0.92f * 2.f * PI / 60.f) * d.wheelRadius / (d.topSpeed * 0.9f);
    c->mEngine.mInertia = 0.35f;
    if (d.drive == "awd") {
        c->mDifferentials.resize(2);
        c->mDifferentials[0].mLeftWheel = 0; c->mDifferentials[0].mRightWheel = 1; c->mDifferentials[0].mEngineTorqueRatio = 0.45f;
        c->mDifferentials[1].mLeftWheel = 2; c->mDifferentials[1].mRightWheel = 3; c->mDifferentials[1].mEngineTorqueRatio = 0.55f;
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
            if (braking && !(handbrakeOn && i >= 2)) longFriction = 1.05f * def.grip; // anti-lock: keep each tyre at its best
            outLong = longFriction * suspImpulse * gripScale;
            float used = std::fabs(constraint->GetWheel(i)->GetLongitudinalLambda()) / std::max(outLong, 1e-3f);
            float left = std::sqrt(std::max(0.f, 1.f - used * used));
            float keep = i < 2 ? 0.8f : (handbrakeOn ? 0.30f : braking ? 0.88f : def.tailGrip);
            if (i >= 2 && !handbrakeOn && !braking && longSlip < 0.12f) keep = std::max(keep, 0.85f); // tail only goes once the wheels spin up
            outLat = latFriction * suspImpulse * gripScale * std::max(left, keep);
        });

    curPos = prevPos = start;
    curRot = prevRot = q;
    for (auto& m : wheelLocal) m = mat4(1.f);
    postPhysics();
    prevPos = curPos; prevRot = curRot;
}

Vehicle::~Vehicle() {
    phys.system()->RemoveStepListener(constraint);
    phys.system()->RemoveConstraint(constraint);
    phys.bodies().RemoveBody(body);
    phys.bodies().DestroyBody(body);
}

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
    float rate = (std::fabs(target) < std::fabs(steerSmoothed) || target * steerSmoothed < 0) ? lerpf(9.f, 7.f, k) : lerpf(6.5f, 4.2f, k);
    steerSmoothed += clampf(target - steerSmoothed, -rate * dt, rate * dt);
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
        if (shiftWait <= 0) {
            if (g < top && (revs(g) > def.maxRpm * lerpf(0.50f, 0.90f, thrSmooth) || (rpm() > def.maxRpm * 0.97f && revs(g) > def.maxRpm * 0.62f))) { g++; shiftWait = 0.45f; }
            else if (g > 1 && revs(g - 1) < def.maxRpm * lerpf(0.36f, 0.56f, thrSmooth)) { g--; shiftWait = 0.25f; }
        }
        if (thr < 0.01f && road < 1.5f) g = 1;
    }
    if (g != gearNow) { shiftTime = gearNow > 0 && g > 0 ? 0.2f : 0.f; gearNow = g; }
    shiftTime = std::max(0.f, shiftTime - dt);
    float clutch = shiftTime > 0.08f ? 0.f : 1.f - shiftTime / 0.16f;
    clutch *= saturate(0.3f + road / 5.f);
    if (thr < 0.01f && road < 2.5f) clutch = 0; // standing still: no creep
    t.Set(gearNow, clutch);
}

// The most the front wheels turn at this speed: what the tyres can use and no more. Past that a car just ploughs on.
float Vehicle::steerLimit() const {
    float v = std::max(std::fabs(forwardSpeed()), 1.f);
    float useful = std::atan(def.wheelbase * def.grip * gripScale * 9.81f / (v * v)) + 0.105f;
    return std::min(def.maxSteer, useful);
}

float Vehicle::steerFor(float wheelAngle) const { return clampf(wheelAngle / steerLimit(), -1.f, 1.f); }

void Vehicle::applyImpulse(vec3 impulse, vec3 at) {
    phys.bodies().AddImpulse(body, toJ(impulse), toJR(at));
    if (glm::length(impulse) > def.mass * 4.f) tumble = 2.5f; // a blast may flip it: let it
}

void Vehicle::prePhysics(float dt) {
    auto& bi = phys.bodies();
    if (wrecked) { input = {}; input.handbrake = true; steerSmoothed = 0; }
    vec3 v = velocity();
    float fwdSpeed = forwardSpeed();
    float spd = glm::length(v);
    float forwardIn = 0, brakeIn = 0;
    if (input.throttle > 0.02f) {
        if (fwdSpeed < -1.f) brakeIn = input.throttle; else forwardIn = input.throttle;
    }
    if (input.brake > 0.02f) {
        if (fwdSpeed > 1.f) brakeIn = std::max(brakeIn, input.brake); else forwardIn = -input.brake;
    }
    braking = brakeIn > 0.05f || (input.brake > 0.05f && fwdSpeed > 0.5f);
    appliedThrottle = std::fabs(forwardIn);
    handbrakeOn = input.handbrake;
    int grounded = 0;
    for (int i = 0; i < 4; i++) grounded += constraint->GetWheel(i)->HasContact() ? 1 : 0;

    // slide angle: where it is going against where it points, + = travelling to the right of the nose
    vec3 rightDir = curRot * vec3(-1, 0, 0);
    float side = glm::dot(v, rightDir);
    float slide = spd > 3.f && fwdSpeed > -0.5f * spd ? std::atan2(side, fwdSpeed) : 0.f;
    // hold on to "this is a deliberate slide" for a moment after the handbrake, or while the power keeps the tail out
    if (input.handbrake && spd > 4.f) drift = 1.f;
    else if (drift > 0 && input.throttle > 0.4f && std::fabs(slide) > 0.12f) drift = std::max(0.f, drift - dt * 0.35f);
    else drift = std::max(0.f, drift - dt * 1.6f);

    float limit = steerLimit();
    if (input.handbrake) limit = std::max(limit, std::min(def.maxSteer, 0.42f));
    float angle = steerSmoothed * limit; // + = right
    // In a slide the wheels turn toward where the car is going, as hands on a wheel would let them. Steering into it adds to that.
    if (std::fabs(slide) > 0.05f && grounded >= 2) {
        float over = slide - 0.05f * (slide > 0 ? 1.f : -1.f);
        angle += over * (input.handbrake ? 0.15f : 0.75f);
    }
    angle = clampf(angle, -def.maxSteer, def.maxSteer);
    auto* c = static_cast<WheeledVehicleController*>(constraint->GetController());
    shiftGears(forwardIn, dt);
    // Traction help: no more pull than the driven tyres can put down, going by the weight on them right now. Tame cars
    // stay just inside it; the muscle car is let well past, so it can light up its rear tyres.
    if (forwardIn != 0) {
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
    c->SetDriverInput(forwardIn, angle / def.maxSteer, brakeIn, input.handbrake ? 1.f : 0.f);
    if (occupied && (forwardIn != 0 || std::fabs(steerSmoothed) > 0.01f || brakeIn > 0 || input.handbrake)) bi.ActivateBody(body);

    // Stability help: the tyres do the turning, this only takes the sharp edges off. It damps the yaw toward what the
    // front wheels ask for, and past a certain slide angle holds the tail so a slide is caught instead of a spin.
    if (occupied && grounded >= 3 && spd > 3.f) {
        float w = bi.GetAngularVelocity(body).GetY();       // + = turning left
        float Iyaw = def.mass * (def.size.z * def.size.z + def.size.x * def.size.x) / 12.f;
        float cap = def.grip * gripScale * 9.81f / std::max(spd, 4.f);
        float want = clampf(-fwdSpeed * std::tan(steerSmoothed * limit) / def.wheelbase, -cap, cap);
        float acc = (want - w) * lerpf(def.stability * lerpf(1.6f, 3.f, saturate((spd - 12.f) / 25.f)), 0.35f, drift);
        if (input.handbrake) acc = (-steerSmoothed * 2.1f * saturate((spd - 3.f) / 7.f) - w) * 2.2f; // swings round at a steady rate
        float hold = input.handbrake ? 1.35f : lerpf(0.14f, 0.7f, drift); // slide angle allowed before the tail is held
        float over = std::max(0.f, std::fabs(slide) - hold) * (slide > 0 ? 1.f : -1.f);
        acc += clampf(-over * 16.f, -7.f, 7.f);             // nose is left of the travel direction (slide > 0): turn it right
        bi.AddTorque(body, toJ(vec3(0, Iyaw * clampf(acc, -8.f, 8.f), 0)));
    }

    // Anti-tip: resist body roll while any wheel touches the ground (the moment a car starts to go over is
    // exactly when wheels lift, so this must not wait for three on the ground). Capped, and switched off for a
    // moment after big crashes and blasts so those can still roll a car.
    if (lastImpact > 6.f) tumble = std::max(tumble, 1.5f);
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
        float gain = grounded >= 3 ? 40.f : 60.f; // two wheels in the air: pull harder
        // positive torque about +fwd swings +up toward -flatRight, i.e. reduces positive roll
        float rollTorque = clampf(Iroll * (gain * excess - (excess != 0.f ? 7.f : 0.6f) * rollRate), -Iroll * 45.f, Iroll * 45.f);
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
        float power = def.torque * 0.85f * def.maxRpm * 0.85f / 9.55f;
        float cd = power / (def.topSpeed * def.topSpeed * def.topSpeed) * 0.93f;
        vec3 drag = -v * (spd * cd);
        if (grounded) drag -= v / spd * def.mass * (0.13f + (appliedThrottle < 0.05f && spd > 2.f ? 0.55f : 0.f)); // and engine braking off the throttle
        vec3 down = vec3(0, -1, 0) * spd * spd * (grounded ? 0.8f : 0.f);
        bi.AddForce(body, toJ(drag + down));
    }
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
    lastVel = v;
    mat4 bodyInv = glm::inverse(glm::translate(mat4(1.f), curPos) * glm::mat4_cast(curRot));
    float maxSlip = 0;
    for (int i = 0; i < 4; i++) {
        RMat44 wt = constraint->GetWheelWorldTransform(i, Vec3::sAxisY(), Vec3::sAxisX());
        mat4 m;
        for (int c = 0; c < 4; c++) {
            Vec4 col = wt.GetColumn4(c);
            m[c] = vec4(col.GetX(), col.GetY(), col.GetZ(), col.GetW());
        }
        wheelLocal[i] = bodyInv * m;
        auto* w = static_cast<const WheelWV*>(constraint->GetWheel(i));
        WheelState& ws = wheels[i];
        ws.contact = w->HasContact();
        ws.slide = 0;
        if (ws.contact) {
            RVec3 cp = w->GetContactPosition(); ws.point = vec3(cp.GetX(), cp.GetY(), cp.GetZ()); ws.normal = fromJ(w->GetContactNormal());
            vec3 pv = fromJ(phys.bodies().GetPointVelocity(body, cp));
            float along = glm::dot(pv, fromJ(w->GetContactLongitudinal())), across = glm::dot(pv, fromJ(w->GetContactLateral()));
            float spin = w->GetAngularVelocity() * def.wheelRadius - along;       // tread speed over the road
            // m/s of rubber dragged across the road, less what a rolling tyre does anyway
            float scrub = std::sqrt(spin * spin + across * across) - 1.2f - 0.1f * glm::length(pv);
            ws.slide = saturate(scrub / 4.f);
        }
        maxSlip = std::max(maxSlip, ws.slide);
    }
    slip = maxSlip;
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
    curPos = prevPos = at; curRot = prevRot = q; lastVel = vec3(0); lastImpact = 0;
}

vec3 Vehicle::doorPosition() const { return curPos + curRot * vec3(def.size.x * 0.5f + 0.9f, -bodyHalfH, 0.2f); }

InstanceData makeInstance(const mat4& m, dvec3 cam) {
    InstanceData d;
    vec3 t = vec3(dvec3(vec3(m[3])) - cam);
    d.row0 = vec4(m[0][0], m[1][0], m[2][0], t.x);
    d.row1 = vec4(m[0][1], m[1][1], m[2][1], t.y);
    d.row2 = vec4(m[0][2], m[1][2], m[2][2], t.z);
    return d;
}

void Vehicle::render(Renderer& r, GpuMesh* wheelMesh, dvec3 cam, float alpha, bool headlights) const {
    vec3 p = interpPosition(alpha);
    quat q = interpRotation(alpha);
    mat4 bodyM = glm::translate(mat4(1.f), p) * glm::mat4_cast(q);
    InstanceData paintI = makeInstance(bodyM, cam);
    paintI.color = vec4(glm::pow(paint, vec3(2.2f)), 1);
    r.draw(def.paintMesh, paintI);
    InstanceData trimI = makeInstance(bodyM, cam);
    trimI.params = vec4(braking ? 1.f : 0.25f, 0, headlights ? 1.f : 0.f, 0);
    r.draw(def.trimMesh, trimI);
    for (int i = 0; i < 4; i++) {
        mat4 wm = bodyM * wheelLocal[i];
        wm = wm * glm::scale(mat4(1.f), vec3(def.wheelRadius, def.wheelWidth, def.wheelRadius));
        r.draw(wheelMesh, makeInstance(wm, cam));
    }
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
