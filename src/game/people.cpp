// Casting: who walks the streets of Port Solace.
#include "game/human.h"

static vec3 pick(Rng& r, std::initializer_list<uint32_t> a) { return rgb(a.begin()[r.next() % a.size()]); }

Outfit randomPerson(Rng& r) {
    Outfit o;
    o.female = r.chance(0.48f);
    o.face = (uint8_t)r.irange(0, 2);
    struct Tone { uint32_t skin; float dark; };
    static const Tone TONES[] = {{0xecccb6, 0}, {0xe2baa0, 0}, {0xd4a98c, 0.2f}, {0xc29678, 0.4f}, {0xaa7f62, 0.6f}, {0x8c6349, 0.9f}, {0x6e4a37, 1}, {0x523729, 1}};
    const Tone& t = TONES[r.next() % 8];
    o.skin = glm::clamp(rgb(t.skin) * r.range(0.95f, 1.04f), vec3(0), vec3(1));
    // darker skin mostly goes with dark hair and eyes, fair skin with anything
    if (r.chance(t.dark)) { o.hair = pick(r, {0x14100e, 0x1c1411, 0x2a1c14}); o.eyes = pick(r, {0x3a2212, 0x2a180e}); }
    else { o.hair = pick(r, {0x2a1c14, 0x4a3020, 0x6e4a2c, 0xa8804a, 0xd2b070, 0x8a3c1e, 0x1a1412}); o.eyes = pick(r, {0x5a86a8, 0x4a7a5a, 0x6a4a2a, 0x3a2212, 0x7a8a90}); }
    bool old = r.chance(0.12f);
    if (old) o.hair = pick(r, {0xb8b4ae, 0x8c8a88, 0xd8d6d2});
    if (o.female) {
        static const uint8_t H[] = {HAIR_LONG, HAIR_LONG, HAIR_BOB, HAIR_PONY, HAIR_PONY, HAIR_BUN, HAIR_CURLY};
        o.hairStyle = H[r.next() % 7];
        if (t.dark > 0.85f && r.chance(0.35f)) o.hairStyle = HAIR_AFRO;
    } else {
        static const uint8_t H[] = {HAIR_SHORT, HAIR_SHORT, HAIR_QUIFF, HAIR_QUIFF, HAIR_BUZZ, HAIR_CURLY, HAIR_NONE};
        o.hairStyle = H[r.next() % 7];
        if (t.dark > 0.85f) { static const uint8_t K[] = {HAIR_BUZZ, HAIR_BUZZ, HAIR_AFRO, HAIR_CURLY, HAIR_NONE}; o.hairStyle = K[r.next() % 5]; }
        o.beard = r.chance(0.35f) ? r.range(0.7f, 1.f) : r.range(0.f, 0.35f);
    }
    o.build = clampf(r.range(-0.8f, 0.7f) + (r.chance(0.2f) ? 0.7f : 0.f), -0.9f, 1.3f);
    if (o.female) o.build = clampf(o.build, -0.8f, 0.9f);
    static const uint8_t TM[] = {TOP_TEE, TOP_TEE, TOP_POLO, TOP_FLORAL, TOP_FLORAL, TOP_TANK, TOP_SHIRT, TOP_HOODIE, TOP_STRIPED, TOP_SUIT, TOP_JACKET};
    static const uint8_t TF[] = {TOP_TEE, TOP_TANK, TOP_TANK, TOP_STRIPED, TOP_FLORAL, TOP_SHIRT, TOP_JACKET, TOP_TEE, TOP_HOODIE};
    o.top = o.female ? TF[r.next() % 9] : TM[r.next() % 11];
    o.shirt = pick(r, {0xe9e4d8, 0x2b3850, 0xc6473f, 0x4c9ab8, 0xe3b84a, 0x4f9a70, 0xe58aa6, 0x2a2a2c, 0xf3f1ec, 0x7a5a9c, 0xe08a4a, 0x3aa6a0, 0x8a6e52});
    o.shirt2 = pick(r, {0xf2efe6, 0x1f2a44, 0xe35a4a, 0xf0c85a, 0x202020, 0xf090a8, 0x2f7d78});
    if (glm::length(o.shirt - o.shirt2) < 0.3f) o.shirt2 = glm::length(o.shirt) > 0.9f ? rgb(0x20283a) : rgb(0xf0ece2);
    if (o.top == TOP_FLORAL) o.shirt = pick(r, {0x1f6f78, 0xc6473f, 0x23406e, 0x2f7d4f, 0xe08a4a, 0x26262a, 0xe58aa6});
    float b = r.f();
    if (o.top == TOP_SUIT) { o.bottom = BOT_SLACKS; o.shoe = SHOE_DRESS; o.shirt = pick(r, {0x2a2f3c, 0x3a3a3e, 0x20304e, 0xc9b896, 0x5a5650}); o.pants = o.shirt; o.shirt2 = pick(r, {0xf2f2f0, 0xc8d8ea, 0xf0d8d8}); o.shoes = pick(r, {0x1a1210, 0x4a2c1a}); return o; }
    if (o.female && b < 0.25f) o.bottom = BOT_SKIRT;
    else if (b < 0.50f && o.top != TOP_SHIRT && o.top != TOP_JACKET) o.bottom = BOT_SHORTS;
    else o.bottom = r.chance(0.7f) ? BOT_JEANS : BOT_SLACKS;
    o.pants = o.bottom == BOT_JEANS ? pick(r, {0x2c3f63, 0x3f5f8c, 0x232a3c, 0x5c7da6, 0x25252a}) : pick(r, {0xc6b48c, 0x35383f, 0x6d6a52, 0xe4ddcc, 0x2a3350, 0x7d5a44, 0x9aa0a4});
    o.shoe = r.chance(0.8f) ? SHOE_SNEAKER : (r.chance(0.5f) ? SHOE_BOOT : SHOE_DRESS);
    o.shoes = o.shoe == SHOE_SNEAKER ? pick(r, {0xf0efea, 0x26262a, 0xc8413a, 0x3f6fa8, 0xd8d0c0}) : pick(r, {0x2a1c14, 0x5a3a22, 0x18181a});
    if (r.chance(0.17f) && o.hairStyle != HAIR_AFRO && o.hairStyle != HAIR_BUN) { o.hat = r.chance(0.85f) ? HAT_CAP : HAT_BEANIE; o.hatColor = pick(r, {0x26262a, 0xb03a34, 0x23406e, 0xe9e4d8, 0x3a6a4a}); }
    o.shades = r.chance(0.28f);
    if (o.hat == HAT_NONE) o.hatColor = rgb(0x121214); // frame colour of the glasses
    return o;
}

Outfit policeOutfit(Rng& r, bool swat) {
    Outfit o = randomPerson(r);
    o.build = clampf(o.build, -0.4f, 0.9f);
    o.top = TOP_UNIFORM; o.bottom = BOT_SLACKS; o.shoe = SHOE_BOOT;
    o.shirt = rgb(0x2c4068);  // navy uniform
    o.pants = rgb(0x1c2438);
    o.shoes = rgb(0x121214);
    o.hat = HAT_POLICE; o.hatColor = rgb(0x18203a); o.shirt2 = rgb(0xc0a040);
    o.shades = r.chance(0.35f);
    if (o.hairStyle == HAIR_LONG || o.hairStyle == HAIR_AFRO || o.hairStyle == HAIR_BOB) o.hairStyle = HAIR_PONY;
    if (swat) {
        o.shirt = rgb(0x20242a); o.pants = rgb(0x1a1d22); o.hatColor = rgb(0x1c2026);
        o.top = TOP_TACTICAL; o.hat = HAT_HELMET; o.goggles = true; o.shades = false; o.vest = true;
    }
    return o;
}
