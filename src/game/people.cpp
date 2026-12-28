// Casting: who walks the streets of Port Solace. Colours are mixed rather than picked from a list, and every face, haircut and garment
// has its own proportions (shapeBody in shaders/skin.glsl), so two people practically never come out the same.
#include "game/human.h"
#include <algorithm>

static vec3 pick(Rng& r, std::initializer_list<uint32_t> a) { return rgb(a.begin()[r.next() % a.size()]); }
static uint8_t one(Rng& r, std::initializer_list<int> a) { return (uint8_t)a.begin()[r.next() % a.size()]; }
static vec3 hsv(float h, float s, float v) {
    auto k = [&](float n) { float x = std::fmod(n + h * 6.f, 6.f); return v - v * s * clampf(std::min(x, 4.f - x), 0.f, 1.f); };
    return vec3(k(5), k(3), k(1));
}
static vec3 nudge(Rng& r, vec3 c, float a) { return glm::clamp(c * r.range(1 - a, 1 + a) + vec3(r.range(-a, a), r.range(-a, a), r.range(-a, a)) * 0.35f, vec3(0.03f), vec3(0.97f)); }
// Swings both ways, mostly small.
static float bell(Rng& r) { return clampf((r.f() + r.f() + r.f() - 1.5f) * 0.95f, -1.f, 1.f); }

static vec3 dye(Rng& r) { // what cloth comes in
    float t = r.f(), h = r.f();
    if (t < 0.13f) return nudge(r, vec3(r.range(0.86f, 0.95f)), 0.03f);
    if (t < 0.27f) return nudge(r, vec3(r.range(0.10f, 0.20f)), 0.05f);
    if (t < 0.37f) return nudge(r, vec3(r.range(0.35f, 0.65f)), 0.05f);
    if (t < 0.50f) return hsv(r.range(0.06f, 0.14f), r.range(0.18f, 0.45f), r.range(0.40f, 0.85f)); // sand, khaki, brown
    if (t < 0.68f) return hsv(h, r.range(0.20f, 0.38f), r.range(0.72f, 0.92f));                     // pastel
    if (t < 0.88f) return hsv(h, r.range(0.55f, 0.78f), r.range(0.48f, 0.82f));
    return hsv(h, r.range(0.55f, 0.75f), r.range(0.18f, 0.36f));                                     // deep
}
static vec3 against(Rng& r, vec3 a) { // a second colour that shows up on the first
    vec3 best(0); float bd = -1;
    for (int i = 0; i < 4; i++) { vec3 c = dye(r); float d = glm::length(c - a); if (d > 0.45f) return c; if (d > bd) { bd = d; best = c; } }
    return best;
}

Outfit randomPerson(Rng& r, Sex sex) {
    Outfit o; Looks& k = o.looks;
    o.female = r.chance(0.48f); // drawn either way, so that asking for one doesn't change who else turns up
    if (sex != Sex::Any) o.female = sex == Sex::Woman;
    o.face = (uint8_t)r.irange(0, 2);
    k.headW = bell(r); k.jaw = bell(r); k.chin = bell(r); k.noseL = bell(r); k.noseW = bell(r); k.eyeGap = bell(r); k.brow = bell(r); k.lips = bell(r);

    static const uint32_t TONE[] = {0xf0d2be, 0xe2baa0, 0xd4a98c, 0xc29678, 0xaa7f62, 0x8c6349, 0x6e4a37, 0x4c3225};
    float tone = r.f() * 6.99f, dark = saturate((tone - 1.2f) / 4.f);
    o.skin = nudge(r, glm::mix(rgb(TONE[(int)tone]), rgb(TONE[(int)tone + 1]), tone - (int)tone), 0.04f);
    // darker skin mostly goes with dark hair and eyes, fair skin with anything
    if (r.chance(dark)) { o.hair = glm::mix(rgb(0x120e0c), rgb(0x34241a), r.f()); o.eyes = glm::mix(rgb(0x24160c), rgb(0x4a2c18), r.f()); }
    else {
        float t = r.f();
        o.hair = t < 0.55f ? glm::mix(rgb(0x1e1511), rgb(0x744e30), r.f()) : t < 0.85f ? glm::mix(rgb(0x8a6238), rgb(0xdcc088), r.f()) : glm::mix(rgb(0x6a2c18), rgb(0xb85a28), r.f());
        o.eyes = nudge(r, pick(r, {0x5a86a8, 0x4a7a5a, 0x6a4a2a, 0x3a2212, 0x7a8a90, 0x7a6438}), 0.1f);
    }
    k.age = r.chance(0.22f) ? r.range(0.4f, 1.f) : r.chance(0.3f) ? r.range(0.05f, 0.4f) : 0.f;
    bool old = k.age > 0.6f;
    if (old) o.hair = glm::mix(o.hair, vec3(r.range(0.55f, 0.85f)) * vec3(1, 0.99f, 0.96f), r.range(0.6f, 1.f));
    bool dyed = !old && r.chance(o.female ? 0.14f : 0.06f);
    if (dyed) o.hair = hsv(r.f(), r.range(0.45f, 0.75f), r.range(0.40f, 0.80f));
    k.streak = o.hair;
    if (r.chance(o.female ? 0.40f : 0.12f)) k.streak = r.chance(0.8f) ? glm::mix(o.hair, rgb(0xd8b680), r.range(0.25f, 0.8f)) : hsv(r.f(), 0.6f, 0.75f);
    if (dark < 0.45f && r.chance(0.35f)) k.freckles = r.range(0.35f, 1.f);

    if (o.female) {
        o.hairStyle = one(r, {HAIR_LONG, HAIR_LONG, HAIR_BOB, HAIR_PONY, HAIR_BUN, HAIR_CURLS, HAIR_CURLY, HAIR_UNDER});
        if (dark > 0.65f && r.chance(0.6f)) o.hairStyle = one(r, {HAIR_AFRO, HAIR_LOCS, HAIR_CURLS, HAIR_BUZZ, HAIR_BUN});
        k.lipstick = r.chance(0.45f);
    } else {
        o.hairStyle = one(r, {HAIR_SHORT, HAIR_SHORT, HAIR_QUIFF, HAIR_UNDER, HAIR_UNDER, HAIR_BUZZ, HAIR_CURLY, HAIR_NONE, HAIR_BUN});
        if (r.chance(0.07f)) o.hairStyle = HAIR_LONG;
        if (dark > 0.65f && r.chance(0.8f)) o.hairStyle = one(r, {HAIR_BUZZ, HAIR_BUZZ, HAIR_AFRO, HAIR_CURLY, HAIR_NONE, HAIR_LOCS, HAIR_UNDER});
        if (k.age > 0.35f && r.chance(0.45f)) o.hairStyle = r.chance(0.7f) ? HAIR_RECEDE : HAIR_NONE;
        o.beard = r.chance(0.42f) ? r.range(0.7f, 1.f) : r.range(0.f, 0.4f);
        k.beard = o.beard > 0.6f ? one(r, {0, 0, 1, 2, 3, 4}) : 0;
    }
    k.hairTop = bell(r); k.hairSide = bell(r); k.hairLen = r.range(-0.8f, 1.f);
    o.build = clampf(r.range(-0.9f, 0.8f) + (r.chance(0.2f) ? 0.7f : 0.f), -0.95f, 1.35f);
    if (o.female) o.build = clampf(o.build, -0.9f, 1.05f);

    o.top = o.female ? one(r, {TOP_TEE, TOP_TEE, TOP_TANK, TOP_TANK, TOP_STRIPED, TOP_FLORAL, TOP_SHIRT, TOP_JACKET, TOP_HOODIE, TOP_POLO})
                     : one(r, {TOP_TEE, TOP_TEE, TOP_TEE, TOP_POLO, TOP_FLORAL, TOP_FLORAL, TOP_TANK, TOP_SHIRT, TOP_SHIRT, TOP_HOODIE, TOP_STRIPED, TOP_SUIT, TOP_JACKET});
    o.shirt = dye(r); o.shirt2 = against(r, o.shirt);
    if (o.top == TOP_FLORAL && glm::length(o.shirt) > 1.25f) o.shirt = hsv(r.f(), 0.6f, 0.45f);
    k.patSize = r.range(0.022f, 0.075f);
    switch (o.top) {
    case TOP_TEE: if (r.chance(0.55f)) k.pattern = one(r, {PAT_HOOPS, PAT_DOTS, PAT_YOKE, PAT_SLEEVES, PAT_SLEEVES, PAT_CAMO, PAT_DYE, PAT_BAND, PAT_FADE, PAT_HALVES}); break;
    case TOP_TANK: if (r.chance(0.4f)) k.pattern = one(r, {PAT_HOOPS, PAT_DOTS, PAT_DYE, PAT_BAND, PAT_FADE, PAT_CAMO}); break;
    case TOP_SHIRT: if (r.chance(0.65f)) k.pattern = one(r, {PAT_CHECKS, PAT_CHECKS, PAT_PIN, PAT_PIN, PAT_DOTS}); break;
    case TOP_POLO: if (r.chance(0.5f)) k.pattern = one(r, {PAT_HOOPS, PAT_YOKE, PAT_BAND, PAT_SLEEVES}); break;
    case TOP_HOODIE: if (r.chance(0.45f)) k.pattern = one(r, {PAT_YOKE, PAT_SLEEVES, PAT_BAND, PAT_DYE, PAT_CAMO, PAT_HALVES}); break;
    case TOP_JACKET: if (r.chance(0.35f)) k.pattern = one(r, {PAT_SLEEVES, PAT_YOKE, PAT_CHECKS, PAT_CAMO}); break;
    default: break;
    }
    k.loose = o.top == TOP_SUIT ? 0.f : r.f() * r.f() * (o.top == TOP_JACKET ? 0.6f : o.top == TOP_TANK ? 0.35f : 1.f);
    if (o.female) k.loose *= 0.4f;
    k.shirtLen = o.top == TOP_SUIT ? 0.f : bell(r);
    k.legW = bell(r);
    float b = r.f();
    if (o.top == TOP_SUIT) {
        o.bottom = BOT_SLACKS; o.shoe = SHOE_DRESS;
        o.shirt = r.chance(0.7f) ? hsv(r.range(0.55f, 0.68f), r.range(0.05f, 0.4f), r.range(0.13f, 0.38f)) : hsv(r.range(0.07f, 0.12f), r.range(0.12f, 0.3f), r.range(0.45f, 0.82f));
        o.pants = r.chance(0.8f) ? o.shirt : nudge(r, vec3(0.3f), 0.2f);
        o.shirt2 = r.chance(0.5f) ? vec3(0.95f) : hsv(r.f(), r.range(0.08f, 0.25f), 0.92f);
        o.shoes = glm::mix(rgb(0x140e0c), rgb(0x5a3620), r.f());
    } else {
        if (o.female && b < 0.27f) o.bottom = BOT_SKIRT;
        else if (b < 0.52f && o.top != TOP_JACKET) o.bottom = BOT_SHORTS;
        else o.bottom = r.chance(0.65f) ? BOT_JEANS : BOT_SLACKS;
        if (o.bottom == BOT_JEANS) o.pants = r.chance(0.8f) ? hsv(r.range(0.585f, 0.635f), r.range(0.30f, 0.62f), r.range(0.20f, 0.68f)) : nudge(r, vec3(r.range(0.10f, 0.35f)), 0.05f);
        else o.pants = r.chance(0.5f) ? hsv(r.range(0.07f, 0.13f), r.range(0.15f, 0.40f), r.range(0.35f, 0.88f)) : dye(r);
        if (r.chance(0.3f)) k.trousers = o.bottom == BOT_JEANS ? 2 : o.bottom == BOT_SLACKS ? one(r, {1, 3, 4}) : o.bottom == BOT_SHORTS ? one(r, {1, 4}) : 0;
        o.shoe = r.chance(0.8f) ? SHOE_SNEAKER : (r.chance(0.5f) ? SHOE_BOOT : SHOE_DRESS);
        o.shoes = o.shoe == SHOE_SNEAKER ? (r.chance(0.45f) ? nudge(r, vec3(0.92f), 0.05f) : dye(r)) : glm::mix(rgb(0x140e0c), rgb(0x7a5030), r.f());
        k.backpack = r.chance(0.10f);
        k.ink = r.chance(0.20f);
        k.chain = (o.top == TOP_TEE || o.top == TOP_TANK) && r.chance(0.16f);
    }
    o.hatColor = r.chance(0.6f) ? rgb(0x121214) : r.chance(0.5f) ? rgb(0x5a3a22) : dye(r); // frame colour of the glasses
    bool big = o.hairStyle == HAIR_AFRO || o.hairStyle == HAIR_BUN || o.hairStyle == HAIR_CURLS;
    if (o.top != TOP_SUIT && !big && r.chance(0.24f)) {
        o.hat = one(r, {HAT_CAP, HAT_CAP, HAT_CAP, HAT_BEANIE, HAT_BUCKET, HAT_STRAW, HAT_PHONES});
        o.hatColor = o.hat == HAT_STRAW ? hsv(0.11f, r.range(0.25f, 0.45f), r.range(0.70f, 0.90f)) : dye(r);
    }
    if (r.chance(0.26f)) o.shades = true; else k.glasses = r.chance(old ? 0.45f : 0.14f);
    if (o.hat != HAT_NONE) k.hairTop = std::min(k.hairTop, 0.f);
    if (k.backpack) k.loose *= 0.15f;
    return o;
}

// How much two people look alike at a glance, 0 to about 1.
float alike(const Outfit& a, const Outfit& b) {
    auto near_ = [](vec3 x, vec3 y, float d) { return saturate(1.f - glm::length(x - y) / d); };
    float hair = (a.hairStyle == b.hairStyle ? 0.5f : 0.f) + (a.hairStyle == HAIR_NONE && b.hairStyle == HAIR_NONE ? 0.5f : 0.5f * near_(a.hair, b.hair, 0.35f));
    if (a.hat != b.hat) hair *= 0.4f;
    float cloth = (a.top == b.top ? 0.35f : 0.f) + (a.looks.pattern == b.looks.pattern ? 0.15f : 0.f) + 0.5f * near_(a.shirt, b.shirt, 0.45f);
    float legs = (a.bottom == b.bottom ? 0.5f : 0.f) + 0.5f * near_(a.pants, b.pants, 0.4f);
    float self = 0.6f * near_(a.skin, b.skin, 0.4f) + 0.4f * saturate(1.f - std::fabs(a.build - b.build));
    return (a.female == b.female ? 0.12f : 0.f) + 0.30f * hair + 0.32f * cloth + 0.13f * legs + 0.13f * self;
}

static void plain(Outfit& o) { // for a uniform
    Looks& k = o.looks;
    k.pattern = k.trousers = 0; k.loose = k.shirtLen = k.legW = 0; k.backpack = k.chain = k.ink = false;
}

Outfit policeOutfit(Rng& r, bool swat) {
    Outfit o = randomPerson(r);
    plain(o);
    o.build = clampf(o.build, -0.4f, 0.9f);
    o.top = TOP_UNIFORM; o.bottom = BOT_SLACKS; o.shoe = SHOE_BOOT;
    o.shirt = rgb(0x2c4068);  // navy uniform
    o.pants = rgb(0x1c2438);
    o.shoes = rgb(0x121214);
    o.hat = HAT_POLICE; o.hatColor = rgb(0x18203a); o.shirt2 = rgb(0xc0a040);
    o.shades = r.chance(0.35f); if (o.shades) o.looks.glasses = false;
    o.looks.hairTop = std::min(o.looks.hairTop, 0.f);
    if (o.hairStyle == HAIR_LONG || o.hairStyle == HAIR_AFRO || o.hairStyle == HAIR_BOB || o.hairStyle == HAIR_CURLS || o.hairStyle == HAIR_LOCS) o.hairStyle = o.female ? HAIR_PONY : HAIR_SHORT;
    if (swat) {
        o.shirt = rgb(0x20242a); o.pants = rgb(0x1a1d22); o.hatColor = rgb(0x1c2026);
        o.top = TOP_TACTICAL; o.hat = HAT_HELMET; o.goggles = true; o.shades = o.looks.glasses = false; o.vest = true;
    }
    return o;
}

void wearPlain(Outfit& o) { plain(o); }
