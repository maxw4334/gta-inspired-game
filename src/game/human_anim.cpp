// Procedural animation: planted-foot gait with leg IK, breathing idle, two-handed weapon holds, punches, falls.
#include "game/human.h"
#include "game/weapons.h"
#include <algorithm>

static quat rx(float a) { return glm::angleAxis(a, vec3(1, 0, 0)); }
static quat ry(float a) { return glm::angleAxis(a, vec3(0, 1, 0)); }
static quat rz(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
static vec3 mixv(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
static vec3 safeNorm(vec3 v, vec3 d) { float l = glm::length(v); return l > 1e-5f ? v / l : d; }

void Skeleton::build() {
    auto set = [&](int b, vec3 p, quat q = quat(1, 0, 0, 0)) { bind[b] = {p, q}; };
    set(B_PELVIS, vec3(0, pelvisY, 0));
    set(B_SPINE, vec3(0, spineY, -0.005f));
    set(B_CHEST, vec3(0, chestY, -0.012f));
    set(B_NECK, vec3(0, neckY, -0.022f));
    set(B_HEAD, vec3(0, headY, -0.005f));
    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        int A = i ? B_CLAV_R : B_CLAV_L, L = i ? B_THIGH_R : B_THIGH_L;
        set(A, vec3(s * 0.03f, shoulderY + 0.012f, 0));
        quat q = rz(s * armSpread);
        vec3 d = q * vec3(0, -1, 0), sh(s * shoulderX, shoulderY, -0.018f);
        set(A + 1, sh, q);
        set(A + 2, sh + d * upperArm, q);
        set(A + 3, sh + d * (upperArm + foreArm * 0.5f), q);
        vec3 w = sh + d * (upperArm + foreArm);
        set(A + 4, w, q);
        auto hand = [&](vec3 l) { return w + q * l; }; // hand space: -y fingers, +z thumb, palm toward the thigh
        set(A + 5, hand(vec3(0, -0.092f, 0)), q);
        set(A + 6, hand(vec3(-s * 0.004f, -0.132f, 0)), q);
        set(A + 7, hand(vec3(-s * 0.006f, -0.03f, 0.026f)), q);
        quat ql = rz(s * legSpread);
        vec3 dl = ql * vec3(0, -1, 0), hp(s * hipX, hipY, 0);
        set(L, hp, ql);
        set(L + 1, hp + dl * thigh, ql);
        vec3 an = hp + dl * (thigh + shin);
        set(L + 2, an);
        set(L + 3, an + vec3(0, -ankleH + 0.025f, 0.125f));
    }
}

const Skeleton& skeleton(bool female) {
    static const Skeleton both[2] = {
        [] { Skeleton s{0.183f, 1.430f, 0.092f, 0.925f, 0.285f, 0.255f, 0.43f, 0.415f, 0.083f, 0.97f, 1.07f, 1.23f, 1.50f, 1.585f, 0.75f, 0.10f, {}}; s.build(); return s; }(),
        [] { Skeleton s{0.144f, 1.420f, 0.096f, 0.925f, 0.27f, 0.24f, 0.43f, 0.415f, 0.083f, 0.97f, 1.07f, 1.23f, 1.495f, 1.585f, 0.75f, 0.10f, {}}; s.build(); return s; }()};
    return both[female];
}

// Values read off a table of speeds (m/s), straight lines in between.
template <int N> static float table(const float (&t)[N][2], float v) {
    if (v <= t[0][0]) return t[0][1];
    for (int i = 1; i < N; i++) if (v < t[i][0]) return lerpf(t[i - 1][1], t[i][1], (v - t[i - 1][0]) / (t[i][0] - t[i - 1][0]));
    return t[N - 1][1];
}

// Two steps. About 103 steps a minute walking, 180 running, 205 flat out (counted off reference footage), as people do: speed comes from reach, not from quick feet.
float strideLength(float v) {
    static const float T[][2] = {{0.f, 0.60f}, {0.8f, 1.16f}, {1.35f, 1.57f}, {2.0f, 1.92f}, {2.6f, 2.18f}, {3.5f, 2.60f}, {5.2f, 3.48f}, {7.6f, 4.42f}, {9.f, 4.9f}};
    return table(T, v);
}
// Share of the stride each foot spends on the ground.
float dutyFactor(float v) {
    static const float T[][2] = {{0.f, 0.64f}, {1.35f, 0.61f}, {2.0f, 0.545f}, {2.6f, 0.46f}, {3.5f, 0.385f}, {5.2f, 0.310f}, {7.6f, 0.238f}, {9.f, 0.220f}};
    return table(T, v);
}

void Jolts::knock(Which w, vec3 spin) {
    static const float MOST[N] = {14.f, 19.f, 20.f, 20.f, 13.f, 13.f};
    v[w] += spin; live = true;
    if (float l = glm::length(v[w]); l > MOST[w]) v[w] *= MOST[w] / l;
}

void Jolts::step(float dt) {
    if (!live) return;
    static const float STIFF[N] = {11.f, 15.f, 9.f, 9.f, 13.f, 13.f}, DAMP[N] = {0.55f, 0.45f, 0.50f, 0.50f, 0.65f, 0.65f}, FAR_[N] = {0.75f, 0.70f, 1.25f, 1.25f, 0.55f, 0.55f};
    float most = 0;
    for (float left = std::min(dt, 0.1f); left > 0; left -= 1.f / 120.f) {
        const float h = std::min(left, 1.f / 120.f);
        for (int i = 0; i < N; i++) { v[i] += (a[i] * -(STIFF[i] * STIFF[i]) - v[i] * (2.f * DAMP[i] * STIFF[i])) * h; a[i] += v[i] * h; }
    }
    for (int i = 0; i < N; i++) {
        if (float l = glm::length(a[i]); l > FAR_[i]) { a[i] *= FAR_[i] / l; v[i] *= 0.5f; } // as far as the joint goes
        most = std::max(most, glm::length(a[i]) + glm::length(v[i]) * 0.1f);
    }
    if (most < 0.004f) *this = Jolts();
}

void Kick::shoot(int w, float side) {
    //                                 back   up     side   body   twist
    static const float P[][N] = {{0.075f, 0.460f, 0.055f, 0.200f, 0.170f},   // pistol
                                 {0.028f, 0.055f, 0.018f, 0.040f, 0.030f},   // smg
                                 {0.110f, 0.320f, 0.035f, 0.260f, 0.230f},   // shotgun
                                 {0.055f, 0.100f, 0.020f, 0.095f, 0.080f}};  // rifle
    const float* p = P[w == W_SMG ? 1 : w == W_SHOTGUN ? 2 : w == W_RIFLE ? 3 : 0];
    for (int i = 0; i < N; i++) v[i] += p[i] * (i == Side ? side : 1.f) * (i < Body ? 34.f : 13.f) * 1.85f;
}

void Kick::step(float dt) {
    static const float MOST[N] = {0.12f, 0.55f, 0.11f, 0.30f, 0.28f};
    for (float left = std::min(dt, 0.1f); left > 0; left -= 1.f / 240.f) {
        const float h = std::min(left, 1.f / 240.f);
        for (int i = 0; i < N; i++) {
            const bool back = i < Body && a[i] * v[i] < 0; const float w = back ? 13.f : i < Body ? 34.f : 13.f, z = back ? 0.95f : i < Body ? 0.62f : 0.55f; // thrown up in an instant, brought down by the arms
            v[i] += (-a[i] * w * w - v[i] * 2.f * z * w) * h; a[i] += v[i] * h;
            if (std::fabs(a[i]) > MOST[i]) { a[i] = std::copysign(MOST[i], a[i]); v[i] *= 0.4f; }
        }
    }
}

// Turns the bones first..last about a joint.
static void swingBones(BonePose& o, int first, int last, vec3 about, vec3 a, float k = 1.f) {
    const float l = glm::length(a) * k;
    if (l < 1e-4f) return;
    const quat q = glm::angleAxis(l, glm::normalize(a));
    for (int i = first; i <= last; i++) { o.b[i].p = about + q * (o.b[i].p - about); o.b[i].q = q * o.b[i].q; }
}

static void applyJolts(const Jolts& j, BonePose& o) {
    if (!j.live) return;
    const vec3 *a = j.a, gunAt = glm::conjugate(o.b[B_HAND_R].q) * (o.gun.p - o.b[B_HAND_R].p); const quat gunQ = glm::conjugate(o.b[B_HAND_R].q) * o.gun.q;
    swingBones(o, B_SPINE, B_THUMB_R, o.b[B_SPINE].p, a[Jolts::Chest], 0.45f);
    swingBones(o, B_CHEST, B_THUMB_R, o.b[B_CHEST].p, a[Jolts::Chest], 0.55f);
    swingBones(o, B_NECK, B_HEAD, o.b[B_NECK].p, a[Jolts::Head] - a[Jolts::Chest] * 0.5f); // the head is left behind for a moment
    for (int i = 0; i < 2; i++) {
        const int A = i ? B_UARM_R : B_UARM_L, L = i ? B_THIGH_R : B_THIGH_L; const vec3 arm = a[i ? Jolts::ArmR : Jolts::ArmL];
        swingBones(o, A, i ? B_THUMB_R : B_THUMB_L, o.b[A].p, arm, 0.7f);
        swingBones(o, A + 1, i ? B_THUMB_R : B_THUMB_L, o.b[A + 1].p, arm, 0.3f);
        swingBones(o, L, L + 3, o.b[L].p, a[i ? Jolts::LegR : Jolts::LegL]);
    }
    o.gun = {o.b[B_HAND_R].p + o.b[B_HAND_R].q * gunAt, o.b[B_HAND_R].q * gunQ};
}

void HumanPose::advance(float dt, vec3 vel, float yaw) {
    if (dt <= 0) return;
    jolts.step(dt); kick.step(dt);
    fists += (std::max(saturate(wantFists), strike ? 1.f : 0.f) - fists) * expDecay(wantFists > 0 || strike ? 9.f : 3.5f, dt);
    block += (saturate(wantBlock) - block) * expDecay(14.f, dt);
    if (strike) {
        const StrikeShape s = strikeShape(strike); const float was = strikeT; if (hitch > 0) hitch -= dt; else strikeT += dt * rate / s.secs;
        if (was < s.hit && strikeT >= s.hit) strikeLands = true;
        if (strikeT >= 1.f) { strike = ST_NONE; strikeT = 0; }
    }
    if (reelKind && (reelT += dt / (reelKind == ST_KICK || reelKind == ST_BODY || reelKind == ST_KNEE ? 1.5f : 0.8f)) >= 1.f) reelKind = ST_NONE;
    vec2 f(std::sin(yaw), std::cos(yaw));
    vec2 v(vel.x, vel.z);
    vec2 local(v.x * f.y - v.y * f.x, glm::dot(v, f));
    float hs = glm::length(local);
    if (hs > 9.f) local *= 9.f / hs;
    vec2 before = move;
    move += (local - move) * expDecay(14.f, dt);
    speed = glm::length(move);
    vec2 acc = (move - before) / dt;
    const float slowing = (glm::length(before) - speed) / dt; halt = slowing > 1.2f ? halt + (1 - halt) * expDecay(9.f, dt) : std::max(0.f, halt - dt * (speed > 0.6f ? 4.f : 0.8f));
    accel += (glm::clamp(acc, vec2(-9.f), vec2(9.f)) - accel) * expDecay(7.f, dt);
    // The trunk has a will of its own: left behind when the legs set off, it catches up; when they stop, it goes on for a moment
    // and has to be brought back over the feet.
    {
        const vec2 push = glm::clamp(acc, vec2(-16.f), vec2(13.f)) * vec2(0.022f, 0.027f);
        const float w = 9.5f, z = 0.42f;
        for (float left = std::min(dt, 0.1f); left > 0; left -= 1.f / 120.f) {
            const float h = std::min(left, 1.f / 120.f);
            carryV += ((push - carry) * w * w - carryV * 2.f * z * w) * h; carry += carryV * h;
        }
        carry = glm::clamp(carry, vec2(-0.24f, -0.26f), vec2(0.24f, 0.30f));
    }
    { // loose cloth: dragged back by the air, thrown about by every change of the body's motion, late and a little too far
        const vec3 hip = mo.k > 0.5f ? (mo.hip - vec3(0, 0.92f, 0)) * 0.55f : vec3(std::sin(phase) * 0.012f, 0.010f * std::cos(phase * 2.f), 0) * std::min(speed / 2.f, 1.f);
        const vec3 rest = vec3(-move.x, 0, -move.y) * 0.0065f - vec3(acc.x, 0, acc.y) * 0.0022f - hip;
        for (float left = std::min(dt, 0.1f); left > 0; left -= 1.f / 120.f) { const float h = std::min(left, 1.f / 120.f); looseV += ((rest - loose) * 210.f - looseV * 9.f) * h; loose += looseV * h; }
        if (float l = glm::length(loose); l > 0.06f) { loose *= 0.06f / l; looseV *= 0.6f; }
    }
    phase += std::min(hs, 9.f) * dt * 2.f * PI / (strideLength(speed) * stride); // the ground actually covered, so planted feet stay put
    if (phase > 2000.f * PI) phase -= 2000.f * PI;
    float turn = hasYaw ? clampf(wrapAngle(yaw - lastYaw) / dt, -5.f, 5.f) : 0.f;
    lastYaw = yaw; hasYaw = true;
    bank += (turn * speed * 0.012f - bank) * expDecay(8.f, dt);
    if (wasAir > 0.55f && airborne < wasAir - 1e-4f) land = std::max(land, 1.f);
    wasAir = airborne;
    land *= std::exp(-7.f * dt);
    hit *= std::exp(-7.f * dt);
    shove *= std::exp(-3.2f * dt);
    lead += (clampf(turn * 0.20f, -0.65f, 0.65f) - lead) * expDecay(turn * lead < 0 || std::fabs(turn) < 0.3f ? 4.f : 11.f, dt);
    tired = clampf(tired + (speed > 5.8f ? 0.11f : speed > 3.f ? 0.f : -0.10f) * dt, 0.f, 1.f);
}

void FootPlanter::reset(HumanPose& p) {
    *this = FootPlanter();
    for (int i = 0; i < 2; i++) { p.plant[i] = vec3(0); p.plantYaw[i] = 0; }
    p.sink = 0;
}

void FootPlanter::step(const Skeleton& sk, HumanPose& p, vec3 pos, float yaw, float dt, float scale) {
    if (p.airborne > 0.3f || p.dive > 0 || p.ground > 0 || p.seat > 0 || (live && glm::length(pos - last) > 1.f)) { reset(p); last = pos; return; }
    const float TAU = 2.f * PI;
    const bool go = p.speed > (moving ? 0.22f : 0.35f);
    if (!go && p.speed < 0.06f) { // standing, the gait waits where it will set off: with the foot that has furthest to go, the other one pushing
        const int first = glm::length(off[0]) + 0.3f * std::fabs(offYaw[0]) > glm::length(off[1]) + 0.3f * std::fabs(offYaw[1]) ? 0 : 1;
        float u = dutyFactor(0.35f) + 0.02f - (first ? 0.f : 0.5f), now = p.phase / TAU; // solveHuman: the left foot runs half a stride ahead
        if (std::fabs(now - u - std::round(now - u)) > 0.01f) p.phase = (u + std::ceil(now - u)) * TAU;
    }
    moving = go;
    HumanPose q = p; q.sink = 0; q.strike = q.reelKind = ST_NONE; // a kick leaves the ground of its own accord
    for (int i = 0; i < 2; i++) { q.plant[i] = vec3(0); q.plantYaw[i] = 0; }
    BonePose b; solveHuman(sk, q, b);
    const vec2 fw(std::sin(yaw), std::cos(yaw)), lf(fw.y, -fw.x), here(pos.x, pos.z);
    const float v = glm::length(p.move), duty = dutyFactor(v); const vec2 dir = v > 0.05f ? p.move / v : vec2(0, 1);
    vec2 base[2]; float facing[2]; bool down[2];
    for (int i = 0; i < 2; i++) {
        const Xf& f = b.b[i ? B_FOOT_R : B_FOOT_L];
        vec3 x = f.q * vec3(1, 0, 0), z = f.q * vec3(0, 0, 1);
        facing[i] = std::atan2(-x.z, x.x);
        // the ankle travels as the foot rolls over its heel and ball; what stays put is the sole
        const float pitch = std::asin(clampf(-z.y, -1.f, 1.f)), c = std::cos(pitch), s = std::sin(pitch);
        const vec2 piv = pitch > 0 ? vec2(0.13f, sk.ankleH - 0.004f) : vec2(-0.06f, sk.ankleH);
        const vec2 l = vec2(f.p.x, f.p.z) - dir * (piv.y * s - piv.x * c + piv.x);
        base[i] = here + (lf * l.x + fw * l.y) * scale;
        float u = p.phase / TAU + (i ? 0.f : 0.5f); u -= std::floor(u);
        down[i] = !go || (p.mo.k > 0.5f ? (p.mo.down >> i & 1) != 0 : u < duty);
    }
    rest = go ? 0.f : rest + dt;
    for (int i = 0; i < 2; i++) {
        if (go) lift[i] = -1;
        if (lift[i] >= 0) { // stepping on the spot
            lift[i] = std::min(1.f, lift[i] + dt / (0.25f - 0.11f * saturate(std::max(std::fabs(offYaw[0]), std::fabs(offYaw[1])) * 2.5f - 1.f)));
            const float k = 1.f - smoothstepf(0.12f, 0.92f, lift[i]);
            off[i] = off0[i] * k; offYaw[i] = yaw0[i] * k; on[i] = false;
            if (lift[i] >= 1.f) lift[i] = -1;
            continue;
        }
        if (!down[i]) { // in the air it finds its way back to the gait before it lands
            on[i] = false;
            const float k = std::exp(-11.f * dt); off[i] *= k; offYaw[i] *= k;
            continue;
        }
        if (!on[i]) { on[i] = true; spot[i] = base[i] + off[i]; spotYaw[i] = yaw + facing[i] + offYaw[i]; }
        off[i] = spot[i] - base[i]; offYaw[i] = wrapAngle(spotYaw[i] - yaw - facing[i]);
        const float most = 0.34f * scale, l = glm::length(off[i]); // a leg only reaches so far: past that the foot is dragged along
        if (l > most) { off[i] *= most / l; spot[i] = base[i] + off[i]; }
        if (const float sgn = i ? 1.f : -1.f, in = sgn * (offYaw[i] + facing[i]); in > 0.30f) { offYaw[i] -= sgn * (in - 0.30f); spotYaw[i] = yaw + facing[i] + offYaw[i]; } // it pivots on its ball rather than point across the other
        if (std::fabs(offYaw[i]) > 0.95f) { offYaw[i] = clampf(offYaw[i], -0.95f, 0.95f); spotYaw[i] = yaw + facing[i] + offYaw[i]; }
    }
    if (!go && lift[0] < 0 && lift[1] < 0) { // feet too far from where they belong: one is picked up and put down
        auto need = [&](int i) { const float in = (i ? 1.f : -1.f) * offYaw[i]; return glm::length(off[i]) / (0.075f * scale) + (in > 0 ? in / 0.26f : -in / 0.42f); }; // toes pointing at each other: that foot goes first
        const int i = need(0) > need(1) ? 0 : 1;
        if (need(i) > 1.f) { lift[i] = 0; off0[i] = off[i]; yaw0[i] = offYaw[i]; }
    }
    float want = 0;
    const float reach = (sk.thigh + sk.shin) * 0.9965f;
    for (int i = 0; i < 2; i++) {
        const vec2 o = off[i] / scale;
        p.plant[i] = vec3(glm::dot(o, lf), lift[i] >= 0 ? (0.03f + 0.16f * std::min(0.3f, glm::length(off0[i]))) * std::sin(PI * lift[i]) : 0.f, glm::dot(o, fw));
        p.plantYaw[i] = offYaw[i];
        if (!on[i]) continue;
        const vec3 hip = b.b[i ? B_THIGH_R : B_THIGH_L].p, an = b.b[i ? B_FOOT_R : B_FOOT_L].p + p.plant[i];
        const float d2 = (an.x - hip.x) * (an.x - hip.x) + (an.z - hip.z) * (an.z - hip.z);
        want = std::max(want, hip.y - an.y - std::sqrt(std::max(0.05f, reach * reach - d2)));
    }
    want = std::min(want, go ? 0.05f : 0.10f);
    p.sink += (want - p.sink) * expDecay(want > p.sink ? 40.f : 9.f, dt);
    live = true; last = pos;
}

// Rotation whose -y runs along `down` and whose +z leans toward `front`.
static quat limbRot(vec3 down, vec3 front) {
    vec3 y = -down;
    vec3 z = front - y * glm::dot(front, y);
    z = glm::length(z) > 1e-4f ? glm::normalize(z) : safeNorm(glm::cross(vec3(1, 0, 0), y), vec3(0, 0, 1));
    return glm::quat_cast(mat3(glm::cross(y, z), y, z));
}

// Two-bone IK: returns the middle joint; `end` is pulled in to where the limb can reach.
static vec3 solveLimb(vec3 a, vec3& end, float l1, float l2, vec3 pole) {
    vec3 d = end - a;
    float len = glm::length(d);
    vec3 dir = len > 1e-5f ? d / len : vec3(0, -1, 0);
    float L = clampf(len, std::fabs(l1 - l2) + 0.02f, (l1 + l2) * 0.9985f);
    end = a + dir * L;
    float x = (l1 * l1 - l2 * l2 + L * L) / (2 * L);
    float h = std::sqrt(std::max(0.f, l1 * l1 - x * x));
    vec3 side = pole - dir * glm::dot(pole, dir);
    return a + dir * x + safeNorm(side, vec3(0, 0, 1)) * h;
}

// Hand orientation from where the fingers point and where the palm faces.
static quat handRot(float s, vec3 fingers, vec3 palm) {
    vec3 f = glm::normalize(fingers), n = safeNorm(palm - f * glm::dot(palm, f), vec3(0, 1, 0));
    // neutral: fingers -y, palm (-s,0,0)
    vec3 y = -f, x = -s * n;
    return glm::quat_cast(mat3(x, y, glm::cross(x, y)));
}

float muzzleLength(int w) {
    switch (w) { case W_PISTOL: return 0.19f; case W_SMG: return 0.34f; case W_SHOTGUN: return 0.62f; case W_RIFLE: return 0.60f; default: return 0.1f; }
}

float girthOf(const Outfit& o) {
    float cloth = o.top == TOP_JACKET || o.top == TOP_SUIT || o.top == TOP_HOODIE ? 0.034f : o.top == TOP_TANK ? 0.018f : 0.028f;
    return cloth + 0.016f * o.looks.loose + 0.022f * std::max(o.build, 0.f) + (o.vest ? 0.020f : 0.f);
}

// Shortest turn from one direction to another.
static quat turnTo(vec3 a, vec3 b) {
    a = safeNorm(a, vec3(0, -1, 0)); b = safeNorm(b, vec3(0, -1, 0));
    vec3 c = glm::cross(a, b); float w = 1.f + glm::dot(a, b);
    return w < 1e-4f ? quat(1, 0, 0, 0) : glm::normalize(quat(w, c));
}

void riseFrom(BonePose& from, vec3 pelvis, vec3 head, float groundY, float scale, float side, HumanPose& pose, vec3& pos, float& yaw) {
    vec3 along = head - pelvis;
    // the nearest way up from how they lie: over onto hands and knees, or sitting up, off whichever hand is underneath
    bool faceDown = (from.b[B_CHEST].q * vec3(0, 0, 1)).y < -0.25f;
    float leftUp = (from.b[B_CHEST].q * vec3(1, 0, 0)).y;
    pose.groundKind = faceDown ? 0 : 1;
    pose.groundSide = std::fabs(leftUp) > 0.25f ? (leftUp > 0 ? -1.f : 1.f) : side;
    if (!faceDown) along = -along;
    yaw = std::atan2(along.x, along.z);
    pos.y = groundY;
    // into the space they are about to be drawn in
    Xf root{pos / scale, glm::angleAxis(yaw, vec3(0, 1, 0))}, inv = inverse(root);
    for (auto& b : from.b) b = inv * b;
    from.gun = inv * from.gun;
}

void riseBlend(const BonePose& from, float fall, BonePose& bp) {
    float k = smoothstepf(1.f, 0.60f, fall);
    for (int i = 0; i < BONE_COUNT; i++) {
        quat a = from.b[i].q;
        if (glm::dot(a, bp.b[i].q) < 0) a = -a;
        bp.b[i] = {glm::mix(from.b[i].p, bp.b[i].p, k), glm::slerp(a, bp.b[i].q, k)};
    }
}

void risePose(HumanPose& pose, float fall) {
    pose.ground = smoothstepf(0.30f, 0.62f, fall);
    pose.crouch = smoothstepf(0.0f, 0.42f, fall) * (pose.groundKind ? 1.f : 0.9f);
}

// A blow in progress, or one just taken, as things for the body to do.
namespace {
struct Blow {
    float drawn = 0, out = 0; // back for it; into it (1 when it lands)
    float yaw = 0, pitch = 0, sink = 0, fwd = 0, hands = 0, leg = 0; int side = -1, legSide = -1; // side: +1 left
};
Blow blowOf(const HumanPose& p) {
    Blow b; if (!p.strike) return b;
    const float T = p.strikeT, H = strikeShape(p.strike).hit, x = saturate((T - H * 0.45f) / (H * 0.55f)), go = x * x * (1.5f - 0.5f * x);
    const bool hold = p.strike == ST_KNEE;
    b.out = go * (1 - smoothstepf(H + (hold ? 0.12f : 0.07f), 0.96f, T)); b.drawn = smoothstepf(0.f, H * 0.6f, T) * (1 - go) * (T < H ? 1.f : 0.f);
    b.side = p.strikeArm ? 1 : -1; b.legSide = p.strike == ST_STOMP ? -1 : b.side; b.hands = smoothstepf(0.f, 0.12f, T) * (1 - smoothstepf(0.72f, 1.f, T));
    //                                 yaw   pitch  sink  fwd      drawn: yaw  pitch  sink
    static const float M[ST_COUNT][7] = {{}, {.36f, .12f, .02f, .06f, -.08f, .02f, .02f}, {.72f, .20f, .04f, .11f, -.34f, .04f, .04f}, {.92f, .16f, .06f, .09f, -.62f, .06f, .05f}, {.58f, .48f, .14f, .10f, -.40f, .30f, .13f},
        {.10f, .06f, .0f, .07f, 0.f, .42f, .04f}, {0.f, .34f, .06f, .13f, 0.f, -.06f, .03f}, {-.30f, -.40f, .0f, .05f, .16f, .06f, .02f}, {0.f, .34f, .03f, .05f, 0.f, -.04f, 0.f}, {.50f, .80f, .22f, .06f, -.36f, .0f, .04f}, {.66f, .40f, .10f, .09f, -.44f, -.08f, .02f}};
    const float* m = M[p.strike]; const float s = -(float)b.side;
    b.yaw = s * (m[0] * b.out + m[4] * b.drawn); b.pitch = m[1] * b.out + m[5] * b.drawn; b.sink = m[2] * b.out + m[6] * b.drawn; b.fwd = m[3] * b.out - 0.03f * b.drawn;
    if (p.strike == ST_KICK || p.strike == ST_STOMP || p.strike == ST_KNEE) b.leg = std::max(b.out, smoothstepf(0.f, H * 0.5f, T) * (T < H ? 1.f : 0.f));
    return b;
}
}

void solveHuman(const Skeleton& sk, const HumanPose& p, BonePose& o) {
    if (p.reelKind == ST_BODY || p.reelKind == ST_KICK || p.reelKind == ST_KNEE) { // the wind is out of them: folded over it, both hands there, then slowly up
        HumanPose q = p; const float e = smoothstepf(0.f, 0.07f, p.reelT) * (1 - smoothstepf(0.35f, 1.f, p.reelT));
        q.reelKind = ST_NONE; q.fold = std::max(p.fold, e * (p.reelKind == ST_BODY ? 0.75f : 1.f)); q.wound = std::max(p.wound, saturate(e * 1.5f)); if (e > 0.05f) q.woundAt = 0; q.fists *= 1 - saturate(e * 1.6f); q.strike = ST_NONE;
        solveHuman(sk, q, o); return;
    }
    const Blow blow = blowOf(p);
    const float TAU = 2.f * PI;
    float v = glm::length(p.move);
    vec2 dir = v > 0.05f ? p.move / v : vec2(0, 1);
    float air = p.airborne, cr = p.crouch;
    float m = smoothstepf(0.08f, 0.7f, v) * (1 - air) * (1 - p.dive);
    float run = smoothstepf(2.3f, 4.8f, v), spr = smoothstepf(5.6f, 7.4f, v), walk = 1 - run;
    float duty = dutyFactor(v);
    float S = strideLength(v) * duty * p.stride;
    float ph = p.phase, mid = ph - PI * duty;     // mid: 0 when the right leg is halfway through its stance
    float t = p.time + p.seed * 7.f;
    float idle = (1 - m) * (1 - air) * (1 - p.dive);
    float back = dir.y < -0.2f ? 1.f : 0.f;
    bool fem = sk.shoulderX < 0.165f;
    // everybody carries themselves differently: how far they slouch, how they swing, which leg they like to rest on
    auto own = [&](float k) { float x = std::sin(p.seed * 12.9898f + k * 78.233f) * 43758.5453f; return x - std::floor(x); };
    const float slouch = lerpf(-0.03f, 0.13f, own(1) * own(1)), swagger = lerpf(0.75f, 1.35f, own(2)), rest = lerpf(0.55f, 1.f, own(3));
    float sway = (fem ? 1.5f : 1.f) * swagger;
    // a gun raised: down into the knees, one shoulder to it, chin to the sights
    const bool longGun = p.weapon == W_SHOTGUN || p.weapon == W_RIFLE || p.weapon == W_SMG;
    const float hasGun = p.weapon >= W_PISTOL && p.weapon <= W_RIFLE ? 1.f : 0.f, aim = p.aim * hasGun;
    const float steady = aim * (1 - cr) * (1 - air) * (1 - saturate(p.seat)) * (1 - 0.7f * run);
    // standing: the weight is on one leg (+1 left) and moves over to the other every few seconds
    const float loose = idle * (1 - cr) * (1 - p.aim) * (1 - p.fists) * (1 - saturate(p.seat)) * (1 - 0.6f * saturate(p.handsUp));
    const float onLeg = clampf(3.2f * std::sin(t * 2.f * PI / lerpf(13.f, 24.f, own(4)) + own(5) * 6.f), -1.f, 1.f), weight = onLeg * (1.5f - 0.5f * onLeg * onLeg) * rest * loose;
    const float off = std::min(glm::length(p.shove), 1.2f), brake = m * saturate(-p.accel.y / 6.f) * (dir.y > 0 ? 1.f : 0.f);

    // ---- where the feet go. On the ground a foot stays put while the body passes over it; in the air it is carried by the
    // hip and knee: heel up behind, knee driven through, shin swinging out ahead.
    struct Foot { float along = 0, up = 0, pitch = 0, u = 0, w = -1; bool down = true; } foot[2];
    const float hAnk = sk.ankleH, reach = (sk.thigh + sk.shin) * 0.9965f;
    const float strike = lerpf(-0.30f, -0.12f, run), push = lerpf(0.66f, 0.92f, run);
    const float front = lerpf(0.44f, 0.42f, run) + spr * 0.02f; // share of the ground contact that is ahead of the hips
    auto planted = [&](float at, float pitch) { // ankle for a foot flat at `at`, then rolled over its heel (-) or ball (+)
        float c = std::cos(pitch), sn = std::sin(pitch);
        vec2 pivot = pitch > 0 ? vec2(0.13f, hAnk - 0.004f) : vec2(-0.06f, hAnk);
        float ay = pivot.y * c + pivot.x * sn, az = pivot.y * sn - pivot.x * c;
        return vec2(at + az + pivot.x, hAnk + ay - pivot.y);
    };
    for (int i = 0; i < 2; i++) {
        Foot& f = foot[i];
        f.u = ph / TAU + (i ? 0.f : 0.5f);
        f.u -= std::floor(f.u);
        if (f.u < duty) {
            float k = f.u / duty;
            f.pitch = k < 0.18f ? strike * (1 - smoothstepf(0.f, 1.f, k / 0.18f)) : (k > 0.5f ? push * std::pow((k - 0.5f) / 0.5f, 1.6f) : 0.f);
            vec2 a = planted(S * (front - k), f.pitch);
            f.along = a.x; f.up = a.y;
        } else { f.down = false; f.w = (f.u - duty) / (1 - duty); }
    }

    // ---- pelvis
    float bob = m * (walk * 0.011f - run * 0.030f) * std::cos(2 * mid);
    // walking, the knee gives under the weight: the hips glide along instead of vaulting over a stiff leg
    float drop = 0.004f + m * (lerpf(0.018f, 0.072f, run) + 0.034f * smoothstepf(0.7f, 2.f, v) * (1 - run)) + idle * 0.006f;
    float shift = weight * 0.050f - std::cos(mid) * (0.030f * walk + 0.014f * run) * m * sway;
    vec3 pel(shift, sk.pelvisY - drop + bob - cr * 0.43f - p.land * 0.15f, -cr * 0.05f);
    // Never higher than the leg on the ground can reach (a foot in the air is let off by how far it is from landing).
    {
        float lim = 9.f, hipDrop = sk.pelvisY - sk.hipY;
        for (auto& f : foot) {
            vec2 a = f.down ? vec2(f.along, f.up) : (f.w < 0.5f ? planted(S * (front - 1), push) : planted(S * front, strike));
            float slack = f.down ? 0.f : 1.2f * std::min(f.w, 1 - f.w);
            float x = std::min(std::fabs(a.x), reach * 0.9f);
            float y = a.y + std::sqrt(reach * reach - x * x) + hipDrop + slack;
            float h = clampf(0.5f + 0.5f * (y - lim) / 0.03f, 0.f, 1.f); // smooth minimum
            lim = lerpf(y, lim, h) - 0.03f * h * (1 - h);
        }
        float h = clampf(0.5f + 0.5f * (lim - pel.y) / 0.03f, 0.f, 1.f);
        pel.y = lerpf(pel.y, lerpf(lim, pel.y, h) - 0.03f * h * (1 - h), m * (1 - cr));
    }
    // where the feet stand when not walking: the resting one ahead and turned out
    auto standAt = [&](int i) { float s = i ? -1.f : 1.f, free = saturate(-s * weight);
        return vec3(s * (0.100f + 0.022f * free + 0.03f * own(6)), hAnk, (i ? 0.03f : -0.02f) + 0.10f * free + brake * (i ? 0.12f : -0.05f)); };
    if (loose > 0) { // as tall as the leg carrying the weight allows, nearly straight
        float y = 9.f;
        for (int i = 0; i < 2; i++) {
            float s = i ? -1.f : 1.f; vec3 a = standAt(i); vec2 d(a.x - pel.x - s * sk.hipX, a.z);
            y = std::min(y, hAnk + std::sqrt(std::max(0.1f, reach * reach - glm::dot(d, d))) + (sk.pelvisY - sk.hipY) + 0.055f * saturate(-s * weight));
        }
        pel.y = lerpf(pel.y, y - p.land * 0.15f, loose);
    }
    pel.y -= 0.07f * off + 0.045f * brake;
    const float sore = p.limp > 0 ? p.limp * m * std::max(0.f, std::cos(mid) * (p.woundSide > 0 ? -1.f : 1.f)) * (1 - p.mo.k * (1 - smoothstepf(2.0f, 2.8f, v))) : 0.f; // the captured limps have it in them; // weight on the bad leg
    pel.y -= 0.075f * sore + 0.075f * p.fold + 0.055f * p.stoop;
    pel.y -= p.sink;
    pel.y -= 0.085f * steady + (0.16f * p.kick.a[Kick::Body] + 0.02f * p.kick.a[Kick::Up]) * (1 - saturate(p.seat)); // the knees give
    pel.z -= 0.24f * p.kick.a[Kick::Body] * (1 - saturate(p.seat));
    if (p.seat > 0) pel = vec3(0, sk.pelvisY - sk.hipY, 0);
    for (auto& f : foot) {
        if (f.down) continue;
        float w = f.w, hipH = pel.y - (sk.pelvisY - sk.hipY);
        vec2 a0 = planted(S * (front - 1), push), a1 = planted(S * front, strike);
        if (dir.y > 0.3f) {
            auto angles = [&](vec2 a) { // thigh angle (+ forward) and knee bend that put the ankle there
                float x = a.x, y = hipH - a.y, d = clampf(std::sqrt(x * x + y * y), 0.3f, reach);
                float bend = PI - std::acos(clampf((sk.thigh * sk.thigh + sk.shin * sk.shin - d * d) / (2 * sk.thigh * sk.shin), -1.f, 1.f));
                float al = std::acos(clampf((sk.thigh * sk.thigh + d * d - sk.shin * sk.shin) / (2 * sk.thigh * d), -1.f, 1.f));
                return vec2(std::atan2(x, y) + al, bend);
            };
            vec2 q0 = angles(a0), q1 = angles(a1);
            float e = w * w * (3 - 2 * w);
            auto hump = [&](float peak) { float k = std::sin(PI * std::pow(w, std::log(0.5f) / std::log(peak))); return k * k; };
            float th = lerpf(q0.x, q1.x, e) + hump(0.66f) * lerpf(0.10f, lerpf(0.34f, 0.56f, spr), run);
            float kn = lerpf(q0.y, q1.y, e) + hump(0.40f) * lerpf(0.52f, lerpf(1.62f, 1.78f, spr), run);
            f.along = sk.thigh * std::sin(th) + sk.shin * std::sin(th - kn);
            f.up = hipH - sk.thigh * std::cos(th) - sk.shin * std::cos(th - kn);
            float free = kn - th + 0.30f * (1 - w);                  // foot hangs off the shin, toes trailing at first
            float hold = smoothstepf(0.f, 0.22f, w) * (1 - smoothstepf(0.72f, 1.f, w));
            f.pitch = lerpf(lerpf(push, strike, e), free, hold);
            f.up = std::max(f.up, hAnk + 0.13f * std::sin(std::max(f.pitch, 0.f)) + 0.012f * hump(0.5f)); // toes clear the ground
        } else { // sideways and backwards: small lifted steps
            float e = w * w * (3 - 2 * w), hump = std::sin(PI * w);
            f.pitch = lerpf(push, strike, smoothstepf(0.05f, 0.9f, w));
            vec2 a = glm::mix(a0, a1, lerpf(w, e, 0.75f));
            f.along = a.x; f.up = a.y + hump * lerpf(0.06f, 0.2f, run);
        }
    }
    float yawP = m * std::cos(ph) * lerpf(0.15f, 0.19f, run) * (back > 0 ? -1.f : 1.f);
    float rollP = -m * std::cos(mid) * lerpf(0.045f, 0.03f, run) * sway + weight * 0.075f;
    float leanF = m * (0.025f + run * 0.23f + spr * 0.18f) * dir.y + p.carry.y + p.shove.y * 0.34f + 0.13f * steady;
    float leanS = p.carry.x + p.bank + p.shove.x * 0.30f + 0.27f * sore * (p.woundSide > 0 ? 1.f : -1.f);
    if (p.woundAt == 2 || p.woundAt == 4) leanS += 0.30f * p.stoop * (p.woundSide > 0 ? 1.f : -1.f); // curled round the bad shoulder
    float breathe = std::sin(t * 1.7f) * (1 - p.tired) + 3.4f * p.tired * std::sin(t * 4.3f);
    float bend = cr * 0.55f + p.land * 0.22f + air * 0.08f;
    quat qPel = ry(yawP) * rz(rollP - leanS * 0.5f) * rx(leanF * 0.5f + bend * 0.4f + p.fold * 0.22f + p.stoop * (p.woundAt == 3 ? 0.32f : 0.26f));
    // a loose stance for a fight: a foot forward, that shoulder with it, knees easy, fists in front of the chest rather than the chin
    const float brawl = p.fists * (1 - air) * (1 - p.dive) * (1 - saturate(p.seat)) * (1 - p.swim) * (1 - p.ground) * (1 - aim) * (1 - saturate(p.handsUp));
    const float shield = p.block * brawl, stance = brawl * (1 - 0.65f * m);
    // the head and shoulders go with what hits them
    const float jar = p.reelKind ? smoothstepf(0.f, 0.09f, p.reelT) * (1 - smoothstepf(0.22f, 0.85f, p.reelT)) : 0.f; const bool round = p.reelKind == ST_HOOK || p.reelKind == ST_LOW || p.reelKind == ST_WHIP, back2 = p.reelKind && !round;
    // aiming turns the shoulders: a long gun side-on, a pistol square
    float punchK = p.punch > 0 ? std::sin(saturate(p.punch * 1.15f) * PI) : 0.f;
    float guard = p.punch > 0 ? smoothstepf(0.f, 0.15f, p.punch) * (1 - smoothstepf(0.75f, 1.f, p.punch)) : 0.f;
    bool throwing = p.weapon == W_GRENADE;
    float ps = throwing || p.punchArm == 0 ? -1.f : 1.f; // which side punches
    float yawC = -yawP * lerpf(1.7f, 2.45f, run) * (1 - 0.6f * aim) + (longGun ? -0.52f : -0.20f) * aim - p.kick.a[Kick::Twist] * aim - ps * punchK * 0.55f + p.hit * 0.55f * p.hitTwist + p.lead * 0.45f * (1 - aim) + weight * 0.05f;
    float pitchC = leanF * 0.25f + bend * 0.35f + breathe * lerpf(0.008f, 0.016f, loose) - aim * p.aimPitch * 0.22f - p.hit * 0.22f + punchK * 0.10f - p.kick.a[Kick::Body] * 0.55f + 0.05f * aim + slouch * (1 - aim) * (1 - run) + p.tired * 0.16f * loose + p.wound * 0.20f * (1 - aim) + p.fold * 0.42f + p.stoop * (p.woundAt == 3 ? 0.42f : 0.38f);
    quat qSp = qPel * ry(yawC * 0.45f) * rx(leanF * 0.25f + bend * 0.35f - p.kick.a[Kick::Body] * 0.45f) * rz((-rollP * 0.8f - leanS * 0.25f));
    quat qCh = qSp * ry(yawC * 0.55f) * rx(pitchC) * rz(-rollP * 0.6f);
    if (p.seat > 0) { // leaning back in the seat, swaying with the car
        qPel = rx(-0.34f); qSp = rz(-leanS * 0.4f) * rx(-0.26f); qCh = rz(-leanS * 0.7f) * ry(-p.steer * 0.06f) * rx(-0.12f + breathe * 0.008f);
    }

    const float gnd = p.ground, gs = p.groundSide; const bool fours = p.groundKind == 0;
    // ---- the capture, where there is one: it takes the gait's place, and everything the moment asks for goes on top of it
    const float mk = p.mo.k * (1 - air) * (1 - p.dive) * (1 - saturate(p.seat)) * (1 - gnd) * (1 - cr) * (p.coverKind == 2 ? 1.f : 1 - p.cover) * (1 - saturate(off * 1.5f));
    const float mkL = mk * lerpf(1.f, m, std::max(aim, brawl)), mkU = mk * (1 - aim) * (1 - guard) * (1 - brawl); // legs, trunk and arms
    quat legQ[2][3], moQ[3]; vec3 moAnkle[2]{vec3(0), vec3(0)}; // set, though only used with a capture: nothing times a stray NaN is still a NaN
    for (auto& l : legQ) for (auto& q : l) q = quat(1, 0, 0, 0);
    for (auto& q : moQ) q = quat(1, 0, 0, 0);
    // How men carry it: hips that stay level and square under shoulders that do the turning. (The recordings are of whoever was in the
    // room, and tools/mocap/gaits.py has them swing their hips further still, which suits some people and not him.)
    const float man = fem ? 0.f : (1 - 0.7f * saturate(p.limp)) * (1 - saturate(p.stoop)) * (dir.y > -0.2f ? 1.f : 0.4f);
    const float going = smoothstepf(1.9f, 2.9f, v) * m * man * smoothstepf(0.45f, 0.80f, dir.y); // he runs, rather than walks, and forwards
    const float atRest = smoothstepf(0.f, 0.6f, p.halt) * (1 - smoothstepf(0.35f, 1.5f, v)) * (1 - 0.7f * saturate(p.limp)) * (1 - saturate(p.stoop + p.fold));
    if (mk > 0) {
        quat rec0 = p.mo.q[0], hold(1, 0, 0, 0); // the recorded hips; and what puts the trunk back where it was once they are quieter
        if (man > 0) {
            const vec3 x = rec0 * vec3(1, 0, 0); const float y = std::atan2(-x.z, x.x), k = man * m * (1 - smoothstepf(0.35f, 0.8f, std::fabs(y)));
            rec0 = ry(-y * 0.55f * k) * rz(-std::asin(clampf(x.y, -1.f, 1.f)) * 0.50f * k) * rec0;
            hold = glm::conjugate(rec0) * p.mo.q[0];
        }
        // Pulling up, the recordings throw the trunk back, sit into the knees and leave a hand out in front for the best part of a
        // second. He comes to rest instead: over his feet, on straight legs, arms down.
        const float upright = p.carry.y + p.shove.y * 0.34f ; // the clips lean into a run already
        const quat lay = rz(-leanS * 0.5f) * rx(upright * 0.5f + bend * 0.4f + p.fold * 0.22f + p.stoop * (p.woundAt == 3 ? 0.32f : 0.26f) + 0.06f * steady);
        moQ[0] = lay * rec0;
        moQ[1] = moQ[0] * rx(upright * 0.25f + bend * 0.35f) * rz(-leanS * 0.25f) * ry(p.lead * 0.2f) * hold * rx(0.045f * going) * p.mo.q[1];
        moQ[2] = moQ[1] * rx(upright * 0.25f + bend * 0.35f + breathe * 0.012f - p.hit * 0.22f + p.wound * 0.20f + p.fold * 0.42f + p.stoop * (p.woundAt == 3 ? 0.42f : 0.38f) + slouch * 0.6f * (1 - run)) * ry(p.lead * 0.25f + p.hit * 0.55f * p.hitTwist) * p.mo.q[2];
        if (atRest > 0) for (int i = 0; i < 3; i++) { const vec3 up = moQ[i] * vec3(0, 1, 0); moQ[i] = rx(std::max(0.f, 0.03f - std::atan2(up.z, up.y)) * atRest * 0.9f) * moQ[i]; }
        const float past = std::max(0.f, p.mo.reach - 1.f);
        const vec3 hips = p.mo.hip - vec3(0, 0.05f * past * m, 0);
        for (int i = 0; i < 2; i++) { // the legs as recorded, on these bones; then longer or shorter steps, turned the way he goes
            const int J = i ? 17 : 13; const float s = i ? -1.f : 1.f;
            quat a = p.mo.q[0] * p.mo.q[J], b = a * p.mo.q[J + 1], c = b * p.mo.q[J + 2];
            vec3 an = hips + rec0 * vec3(s * sk.hipX, 0, 0) + a * vec3(0, -sk.thigh, 0) + b * vec3(0, -sk.shin, 0);
            const vec3 mid0(hips.x + s * 0.085f, 0, hips.z); vec3 d = an - mid0; d.y = 0;
            const quat to = ry(p.mo.side); d = to * d * p.mo.reach; an = vec3(mid0.x + d.x, an.y, mid0.z + d.z);
            c = ry(p.mo.side * 0.6f) * c;
            const vec3 z = c * vec3(0, 0, 1); const float dip = std::asin(clampf(-z.y, -1.f, 1.f)), cd = std::cos(dip), sd = std::sin(dip);
            const float least = dip > 0 ? (sk.ankleH - 0.004f) * cd + 0.13f * sd : sk.ankleH * cd - 0.06f * sd; // the sole neither sinks in nor hovers
            const float over = an.y - least; an.y = least + (over > 0 ? over * smoothstepf(0.f, 0.05f, over) : 0.f);
            moAnkle[i] = an; legQ[i][0] = ry(p.mo.side * 0.4f) * a; legQ[i][1] = ry(p.mo.side * 0.4f) * b; legQ[i][2] = c;
        }
        const float give = 0.07f * off + 0.075f * p.fold + 0.055f * p.stoop + p.sink + 0.085f * steady + 0.15f * p.land + (0.16f * p.kick.a[Kick::Body] + 0.02f * p.kick.a[Kick::Up]);
        // Standing he stands: as tall as his legs allow, give or take a little in the knees. The clips stand about half crouched.
        vec3 stood = hips;
        if (const float tall = std::max(idle, atRest) * (1 - steady) * (1 - brawl) * (1 - saturate(p.land * 2.f)); tall > 0) {
            stood.z = lerpf(hips.z, (moAnkle[0].z + moAnkle[1].z) * 0.5f + 0.045f, tall * 0.9f); // and over his feet, not ahead of them
            float y = 9.f; const float long_ = (sk.thigh + sk.shin) * 0.9965f;
            for (int i = 0; i < 2; i++) { const vec3 d = moAnkle[i] - (vec3(hips.x, hips.y, stood.z) + moQ[0] * vec3(i ? -sk.hipX : sk.hipX, 0, 0)); y = std::min(y, moAnkle[i].y + std::sqrt(std::max(0.2f, long_ * long_ - d.x * d.x - d.z * d.z))); }
            stood.y = lerpf(hips.y, std::max(hips.y, y), tall * 0.92f);
        }
        const vec3 mp = stood + moQ[0] * vec3(0, sk.pelvisY - sk.hipY, 0) - vec3(0, give, 0.24f * p.kick.a[Kick::Body]);
        pel = mixv(pel, mp, mkL);
        qPel = glm::slerp(qPel, moQ[0], mkL); qSp = glm::slerp(qSp, moQ[1], mkL * (1 - 0.6f * aim)); qCh = glm::slerp(qCh, moQ[2], mkU);
    }
    if (gnd > 0) {
        pel = mixv(pel, fours ? vec3(0, 0.50f, -0.20f) : vec3(0, 0.12f, -0.04f), gnd);
        qPel = glm::slerp(qPel, fours ? rx(1.15f) : rz(-gs * 0.10f) * rx(-0.30f), gnd);
        qSp = glm::slerp(qSp, fours ? rx(1.30f) : rz(-gs * 0.18f) * rx(-0.12f), gnd);
        qCh = glm::slerp(qCh, fours ? rx(1.32f) : ry(gs * 0.25f) * rz(-gs * 0.22f) * rx(0.16f), gnd);
    }

    // ---- what catches his eye when nothing else does: a look somewhere every few seconds, each held a while. Mostly small ones.
    float gazeYaw = 0, gazePitch = 0;
    {
        const float beat = t * lerpf(0.30f, 0.44f, own(16)) + own(17) * 19.f, k = std::floor(beat), f = smoothstepf(0.f, 0.17f, beat - k);
        auto spot = [&](float n, float of) { const float h = std::sin(n * 127.1f + own(18) * 311.7f + of) * 43758.5453f, u = (h - std::floor(h)) * 2.f - 1.f; return u * (0.35f + 0.65f * std::fabs(u)); };
        const float room = (1 - 0.75f * saturate(std::fabs(p.lookYaw) * 1.4f)) * (1 - aim) * (1 - p.wound) * (1 - guard) * lerpf(1.f, lerpf(0.75f, 0.35f, run), m);
        gazeYaw = lerpf(spot(k - 1, 0), spot(k, 0), f) * 0.62f * room; gazePitch = lerpf(spot(k - 1, 5.f), spot(k, 5.f), f) * 0.16f * room;
        gazeYaw *= 1 - 0.85f * p.heed; gazePitch *= 1 - 0.85f * p.heed;
    }

    // ---- the trunk is alive: shoulders against hips at every step, further than the recordings have it (loose clothes hide half of
    // it), the hips left behind when he swings round with a gun up, and never quite still while he stands and aims
    if (const float on = (1 - air) * (1 - p.dive) * (1 - gnd) * (1 - saturate(p.seat)) * (1 - p.cover) * (1 - p.swim); on > 0.01f) {
        const quat own_ = glm::conjugate(qPel) * qCh; const float sgn = own_.w < 0 ? -2.f : 2.f;
        float yawX = clampf(sgn * std::atan2(own_.y, std::fabs(own_.w)), -0.6f, 0.6f) * lerpf(0.30f, 0.60f, run) * m * (1 - aim), rollX = clampf(sgn * std::atan2(own_.z, std::fabs(own_.w)), -0.4f, 0.4f) * 0.70f * m * (1 - aim);
        float pitchX = m * run * 0.050f * std::cos(2 * mid + 0.6f) * (1 - 0.5f * aim);
        if (aim > 0) {
            const quat rec = p.mo.q[1] * p.mo.q[2]; const float rs = rec.w < 0 ? -2.f : 2.f; // what the walk under it does to the shoulders
            yawX += aim * (p.mo.k * m * 0.65f * rs * std::atan2(rec.y, std::fabs(rec.w)) + p.lead * 0.22f + 0.028f * std::sin(t * 0.53f) + 0.012f * std::sin(t * 1.31f + 2.f) - (longGun ? 0.f : 0.16f));
            rollX += aim * (p.mo.k * m * 0.75f * rs * std::atan2(rec.z, std::fabs(rec.w)) - p.lead * 0.16f - p.move.x * 0.030f + 0.018f * std::sin(t * 0.71f + 1.f));
            pitchX += aim * (0.045f + 0.016f * std::sin(t * 1.7f) - 0.012f * p.move.y);
            const float hold = aim * (1 - m); qPel = ry(-p.lead * 0.42f * aim - 0.10f * hold) * rz(0.045f * hold * std::sin(t * 0.37f)) * qPel;
        }
        yawX += 0.15f * (clampf(p.lookYaw, -1.f, 1.f) + gazeYaw) * (1 - aim) * (1 - guard); // the shoulders go along with a look
        qSp = qSp * ry(yawX * 0.40f * on) * rz(rollX * 0.45f * on) * rx(pitchX * 0.4f * on);
        qCh = qCh * ry(yawX * on) * rz(rollX * on) * rx(pitchX * on);
    }
    if (p.swim > 0) { // treading water upright, or laid out along the surface, the shoulders rolling with the arms
        const float lay = smoothstepf(0.35f, 1.1f, v), roll = 0.55f * std::sin(p.stroke) * lay, w = p.swim;
        pel = mixv(pel, vec3(0, lerpf(0.90f + 0.03f * std::sin(p.stroke * 2.f), 1.17f, lay), lerpf(0.f, -0.30f, lay)), w);
        qPel = glm::slerp(qPel, rx(lerpf(0.10f, 1.36f, lay)) * ry(roll * 0.5f), w); qSp = glm::slerp(qSp, rx(lerpf(0.08f, 1.33f, lay)) * ry(roll * 0.8f), w); qCh = glm::slerp(qCh, rx(lerpf(0.06f, 1.24f, lay)) * ry(roll), w);
    }

    if (brawl > 0.001f || jar > 0.001f || p.grabbed > 0.001f) {
        const float rock = std::sin(t * 3.1f) * 0.5f + std::sin(t * 1.7f + 1.f) * 0.5f, g = p.grabbed; // never quite still
        const float yaw = brawl * blow.yaw - stance * (0.40f - 0.03f * rock) * (1 - 0.6f * shield) - jar * p.reelSide * (round ? 0.55f : 0.16f);
        const float pit = brawl * blow.pitch + 0.13f * stance + 0.12f * shield + 0.80f * g - jar * (back2 ? 0.34f : -0.05f), rol = -jar * p.reelSide * (round ? 0.18f : 0.05f) + 0.02f * rock * stance;
        qPel = ry(yaw * 0.40f) * rx(pit * 0.22f) * qPel; qSp = ry(yaw * 0.70f) * rx(pit * 0.62f) * rz(rol * 0.5f) * qSp; qCh = ry(yaw) * rx(pit) * rz(rol) * qCh;
        pel += vec3(0.f, -(0.045f + 0.008f * rock) * stance - brawl * blow.sink - 0.05f * g - 0.03f * jar, brawl * blow.fwd - 0.10f * g - 0.06f * std::max(0.f, pit - 0.2f));
        if (blow.leg > 0) pel.x -= blow.legSide * 0.055f * blow.leg * brawl; // over the leg he stands on
    }

    const float cv = p.seat > 0 ? 0.f : p.cover, cs = p.coverSide; const int ck = p.coverKind; // 2 is the ordinary crouch with a hand on the car
    if (cv > 0 && ck != 2) {
        const bool sat = ck == 0;
        pel = mixv(pel, sat ? vec3(0, lerpf(0.33f, 0.62f, m), -0.20f) : vec3(ck == 3 ? cs * 0.05f : 0.f, pel.y - 0.045f, -0.20f), cv);
        qPel = glm::slerp(qPel, sat ? rx(lerpf(-0.14f, 0.12f, m)) : rx(-0.07f), cv);
        qSp = glm::slerp(qSp, sat ? rx(0.02f + 0.1f * m) : ry(ck == 3 ? cs * 0.12f : 0.f) * rx(-0.03f), cv);
        qCh = glm::slerp(qCh, sat ? ry(cs * 0.18f) * rx(0.14f + breathe * 0.012f) : ck == 3 ? ry(cs * 0.30f) * rz(-cs * 0.07f) * rx(0.05f + breathe * 0.01f) : ry(cs * 0.10f) * rx(0.02f + breathe * 0.012f), cv);
    }

    Xf* B = o.b;
    auto rel = [&](int child, int parent) { return sk.bind[child].p - sk.bind[parent].p; };
    B[B_PELVIS] = {pel, qPel};
    B[B_SPINE] = {pel + qPel * rel(B_SPINE, B_PELVIS), qSp};
    B[B_CHEST] = {B[B_SPINE].p + qSp * rel(B_CHEST, B_SPINE), qCh};

    // ---- head: steadier than the body, looks where it is told
    float glance = idle * (1 - aim) * (1 - p.heed) * 0.5f * std::sin(t * 0.21f + 1.3f) * smoothstepf(0.2f, 0.7f, std::sin(t * 0.47f));
    float ly = clampf(p.lookYaw + glance + p.lead * (1 - aim), -1.2f, 1.2f), lp = p.lookPitch * (1 - aim) + aim * (p.aimPitch * 0.75f - 0.05f) + p.kick.a[Kick::Body] * 0.55f;
    if (p.trait == 1 && aim < 0.1f && run < 0.5f) lp -= 0.42f * (1 - air) * (1 - 0.6f * mk);
    if (p.reload >= 0 && hasGun > 0) lp -= 0.42f * smoothstepf(0.04f, 0.20f, p.reload) * (1 - smoothstepf(0.55f, 0.75f, p.reload)); // a look down at what the hands are doing
    quat qLook = ry(ly - yawP * 0.35f * (1 - aim)) * rx(-lp + m * run * 0.12f - m * lerpf(0.012f, 0.030f, run) * std::cos(2 * mid - 0.9f) + p.carry.y * 0.35f + p.dive * -1.1f + slouch * 0.5f * (1 - aim)) * rz((own(7) - 0.5f) * 0.10f * (1 - aim) - weight * 0.05f + -0.25f * leanS + (longGun ? 0.10f * aim : 0.f));
    if (gnd > 0) qLook = glm::slerp(qLook, fours ? rx(0.75f) : rx(0.30f), gnd);
    quat qHead = glm::slerp(qCh, qLook, 0.86f);
    quat qNeck = glm::slerp(qCh, qHead, 0.45f);
    if (mkU > 0) { // as recorded, turned to what there is to look at
        const quat look = ry(ly) * rx(-lp + slouch * 0.3f), nk = qCh * p.mo.q[3], hd = nk * p.mo.q[4], level = glm::slerp(hd, qLook, 0.35f + 0.3f * idle);
        qHead = glm::slerp(qHead, look * glm::conjugate(ry(ly * 0.35f) * rx(-lp * 0.35f)) * level, mkU); qNeck = glm::slerp(qNeck, glm::slerp(nk, qHead, 0.35f), mkU);
    }
    if (p.swim > 0) { const float lay = smoothstepf(0.35f, 1.1f, v); qHead = glm::slerp(qHead, ry(ly * 0.6f) * rx(lerpf(-0.12f, 0.22f, lay)) * rz(0.12f * std::sin(p.stroke) * lay), p.swim); qNeck = glm::slerp(qNeck, glm::slerp(qCh, qHead, 0.5f), p.swim); }
    // ---- the neck is never a post. The head is carried a little ahead of the shoulders; it takes some of every step, late; it is left
    // behind for a moment when the body sets off, stops or swings round; and now and then it looks at something, holds, and lets go.
    if (const float on = (1 - gnd) * (1 - p.swim) * (1 - p.dive) * (1 - 0.5f * saturate(p.seat)) * (1 - 0.8f * aim) * (p.time < 0 ? 0.f : 1.f); on > 0.01f) {
        const float carried = on * (1 - saturate(p.seat)) * lerpf(0.17f, 0.27f, run), step2 = std::cos(2 * mid - 1.3f), late = std::cos(ph - 0.75f) * (back > 0 ? -1.f : 1.f);
        const float back_ = clampf(-p.accel.y * 0.016f, -0.13f, 0.16f), over = clampf(p.accel.x * 0.014f, -0.12f, 0.12f);
        const float yaw = m * lerpf(0.050f, 0.085f, run) * late + gazeYaw * on, nod = m * (lerpf(0.035f, 0.070f, run) * step2 + lerpf(0.03f, 0.10f, run)) + back_ + gazePitch * on, tip = m * lerpf(0.030f, 0.045f, run) * std::cos(mid - 0.6f) + over + 0.12f * gazeYaw;
        qHead = glm::slerp(quat(1, 0, 0, 0), ry(yaw) * rx(nod), on) * qHead * rz(tip * on);
        qNeck = glm::slerp(qNeck, qHead, 0.30f * on) * rx(carried + nod * 0.5f * on) * rz(tip * 0.6f * on);
    }
    if (jar > 0.001f || p.grabbed > 0.001f || shield > 0.001f || brawl > 0.001f) { // snapped back or round, pulled down, or tucked in behind the arms
        const quat k = ry(-jar * p.reelSide * (round ? 0.95f : 0.20f)) * rx(0.70f * p.grabbed + 0.22f * shield + 0.10f * stance + brawl * std::max(0.f, blow.pitch) * 0.35f - jar * (back2 ? 0.62f : -0.05f)) * rz(-jar * p.reelSide * (round ? 0.30f : 0.08f));
        qHead = k * qHead; qNeck = glm::slerp(quat(1, 0, 0, 0), k, 0.6f) * qNeck;
    }
    B[B_NECK] = {B[B_CHEST].p + qCh * rel(B_NECK, B_CHEST), qNeck};
    B[B_HEAD] = {B[B_NECK].p + qNeck * rel(B_HEAD, B_NECK), qHead};

    // ---- legs
    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        int L = i ? B_THIGH_R : B_THIGH_L;
        const Foot& ft = foot[i];
        float h = sk.ankleH, pitch = ft.pitch, u = ft.u;
        float width = lerpf(sk.hipX * 1.05f, lerpf(0.072f, 0.040f, run), m * std::fabs(dir.y));
        float slideX = dir.y < 0 ? 0.5f : 1.f; // walking backwards the foot rolls the other way
        vec3 gait(s * width + dir.x * ft.along * slideX, ft.up, dir.y * ft.along);
        vec3 stand = standAt(i);
        float standPitch = 0, footYaw = s * lerpf(0.12f + 0.14f * own(8) + 0.22f * saturate(-s * weight) + (i ? 0.42f : -0.05f) * steady, 0.06f, m);
        // crouch: right foot planted ahead, left knee down with the heel up
        vec3 low = i ? vec3(-0.13f, h, 0.24f) : vec3(0.12f, h + 0.085f, -0.24f);
        float lowPitch = i ? 0.f : 0.85f;
        stand = mixv(stand, low, cr); standPitch = lowPitch * cr;
        // feet spread to brace while aiming
        if (aim > 0) stand = mixv(stand, i ? vec3(-0.175f, h, -0.19f) : vec3(0.125f, h, 0.21f), aim * (1 - cr));
        if (brawl > 0) stand = mixv(stand, i ? vec3(-0.165f, h, -0.17f) : vec3(0.120f, h, 0.17f), brawl * (1 - cr));
        vec3 ankle = mixv(stand, gait, m);
        float fp = lerpf(standPitch, pitch, m);
        if (mkL > 0) ankle = mixv(ankle, moAnkle[i], mkL);
        if (const float held = (1 - air) * (1 - p.dive) * (1 - gnd) * (1 - p.swim) * (p.seat > 0 ? 0.f : 1.f); held > 0) { ankle += p.plant[i] * held; footYaw += p.plantYaw[i] * held; }
        if (air > 0) {
            vec3 tuck = pel + (i ? vec3(-0.10f, -0.56f, 0.20f) : vec3(0.10f, -0.76f, -0.16f));
            ankle = mixv(ankle, tuck, air); fp = lerpf(fp, i ? 0.35f : 0.75f, air);
        }
        if (p.dive > 0) { ankle = mixv(ankle, pel + vec3(s * 0.12f, i ? -0.84f : -0.80f, i ? -0.04f : -0.16f), p.dive); fp = lerpf(fp, 1.2f, p.dive); }
        if (p.swim > 0) { // a flutter behind him, or slow circles underneath
            const float lay = smoothstepf(0.35f, 1.1f, v), beat = p.stroke * 3.f + (i ? PI : 0.f), turn = p.stroke * 1.5f + (i ? PI : 0.f);
            ankle = mixv(ankle, mixv(pel + vec3(s * (0.16f + 0.08f * std::sin(turn)), -0.72f + 0.10f * std::cos(turn), 0.10f + 0.16f * std::cos(turn)), pel + vec3(s * 0.09f, -0.06f + 0.13f * std::sin(beat), -0.80f), lay), p.swim);
            fp = lerpf(fp, lerpf(0.7f, 2.5f, lay), p.swim);
        }
        if (p.seat > 0) { // feet at the pedals, or flat on the floor
            ankle = vec3(s * (p.driving ? (i ? 0.09f : 0.13f) : 0.11f), -p.seatDrop + h + (p.driving && i ? 0.07f : 0.01f), p.driving ? (i ? 0.74f : 0.66f) : 0.60f);
            vec3 d = ankle - pel; float l = glm::length(d), mx = (sk.thigh + sk.shin) * 0.97f; if (l > mx) ankle = pel + d * (mx / l);
            fp = p.driving && i ? -0.75f : -0.1f;
        }
        // Each foot keeps to its own side, however the body turns over it. Standing they are under the hips, not together.
        const float upright = (1 - air) * (1 - p.dive) * (1 - gnd) * (1 - p.swim) * (1 - cr) * (1 - saturate(p.seat)) * (cv > 0 && ck == 2 ? 1 - cv : 1.f);
        if (upright > 0) {
            const float least = lerpf(0.108f, lerpf(0.082f, 0.076f, run) + 0.018f * man, m), soft = 0.02f, mine = s * (ankle.x - pel.x * 0.6f) - least;
            if (mine < soft) ankle.x += s * upright * ((mine > -soft ? (mine + soft) * (mine + soft) / (4 * soft) : 0.f) - mine);
        }
        vec3 hip = pel + qPel * rel(L, B_PELVIS);
        vec3 pole = qPel * vec3(s * (0.07f + cr * 0.30f), 0, 1.f);
        if (mkL > 0) pole = mixv(pole, legQ[i][0] * vec3(0, 0, 1) + legQ[i][1] * vec3(0, 0, 1), mkL);
        if (p.swim > 0) pole = mixv(pole, mixv(vec3(s * 0.4f, 0.1f, 1.f), vec3(s * 0.15f, -1.f, 0.05f), smoothstepf(0.35f, 1.1f, v)), p.swim);
        if (gnd > 0) { // knees on the ground under the hips, or one knee up and the other leg folded in front
            bool prop = s == gs;
            ankle = mixv(ankle, fours ? vec3(s * 0.13f, 0.09f, hip.z - sk.shin * 0.93f) : prop ? vec3(s * 0.05f, 0.09f, 0.42f) : vec3(s * 0.15f, h, 0.44f), gnd);
            fp = lerpf(fp, fours ? 1.45f : prop ? 0.5f : 0.f, gnd);
            pole = mixv(pole, fours ? vec3(0, -0.6f, 0.8f) : prop ? vec3(s, 0.25f, 0.2f) : vec3(s * 0.15f, 1, 0.1f), gnd);
        }
        if (cv > 0 && ck != 2) {
            const float k = cv * (1 - m), fwd = s == cs ? 0.f : 1.f; // the far foot a little ahead
            ankle = mixv(ankle, ck == 0 ? vec3(s * 0.13f, h, 0.10f + 0.13f * fwd) : vec3(s * (ck == 3 ? 0.13f : 0.10f), h, -0.06f + 0.13f * fwd), k);
            fp = lerpf(fp, 0.f, k); if (ck == 0) pole = mixv(pole, vec3(s * 0.22f, 0.9f, 0.7f), cv);
        }
        if (p.seat > 0) pole = vec3(s * 0.12f, 1.f, 0.3f);
        if (cr > 0 && i == 0) pole = mixv(pole, vec3(0.25f, -0.9f, 0.8f), cr * (1 - m));
        if (upright > 0) { // a knee bends over its own foot, never in toward the other one
            const vec3 d = safeNorm(ankle - hip, vec3(0, -1, 0)); vec3 k = safeNorm(pole - d * glm::dot(pole, d), vec3(0, 0, 1));
            const float least = lerpf(0.09f, 0.06f, m), soft = 0.08f, mine = s * k.x - least;
            if (mine < soft) { k.x += s * ((mine > -soft ? (mine + soft) * (mine + soft) / (4 * soft) : 0.f) - mine); k.z = std::max(k.z, 0.3f); pole = mixv(pole, k, upright); }
        }
        if (const float k = brawl * blow.leg; k > 0 && s == (float)blow.legSide) { // the leg that does the kicking: drawn up, then out and down again
            const float g = blow.out / std::max(blow.leg, 1e-3f); vec3 from, to, pf(s * 0.10f, 0.45f, 1.f), pt; float a0, a1;
            if (p.strike == ST_KICK) { from = vec3(s * 0.10f, 0.52f, 0.26f); to = p.strikeAt.z > 0 ? p.strikeAt : vec3(s * 0.03f, 0.98f, 0.86f); pt = vec3(s * 0.2f, 1.f, 0.35f); a0 = -0.15f; a1 = -1.25f; }
            else if (p.strike == ST_KNEE) { from = vec3(s * 0.11f, 0.24f, -0.34f); to = vec3(s * 0.05f, 0.60f, 0.10f); pt = vec3(0, 0.7f, 1.f); a0 = 0.95f; a1 = 0.75f; }
            else if (p.strikeArm == 0) { from = vec3(s * 0.10f, 0.56f, 0.20f); to = vec3(s * 0.05f, 0.17f, 0.44f); pt = vec3(s * 0.1f, 0.6f, 1.f); a0 = -0.25f; a1 = 0.f; }
            else { from = vec3(s * 0.12f, 0.34f, -0.46f); to = vec3(s * 0.02f, 0.20f, 0.64f); pt = vec3(s * 0.05f, 0.5f, 1.f); a0 = 1.05f; a1 = 0.25f; }
            const vec3 at = mixv(from, to, g) + vec3(0, 0, 0); ankle = mixv(ankle, at, k); fp = lerpf(fp, lerpf(a0, a1, g), k); pole = mixv(pole, mixv(pf, pt, g), k);
            footYaw = lerpf(footYaw, 0.f, k); if (mkL > 0) legQ[i][2] = glm::slerp(legQ[i][2], rx(fp), k);
        }
        vec3 knee = solveLimb(hip, ankle, sk.thigh, sk.shin, pole);
        vec3 front = glm::cross(glm::cross(ankle - hip, pole), ankle - hip);
        front = safeNorm(front, pole);
        B[L] = {hip, limbRot(glm::normalize(knee - hip), front)};
        B[L + 1] = {knee, limbRot(glm::normalize(ankle - knee), front)};
        quat qf = ry(footYaw) * rx(fp);
        if (mkL > 0) qf = glm::slerp(qf, ry(p.plantYaw[i]) * legQ[i][2], mkL);
        B[L + 2] = {ankle, qf};
        // toes stay flat while the heel comes up
        float toe = u < duty ? -saturate(fp) * 0.85f * m : -saturate(fp) * 0.3f * m;
        toe -= saturate(standPitch) * 0.9f * (1 - m) * (1 - air);
        quat qt = rx(toe);
        if (mkL > 0) { // flat on the ground while the heel is up, as recorded otherwise
            const float dip = std::asin(clampf(-(qf * vec3(0, 0, 1)).y, -1.f, 1.f)), low = 1 - smoothstepf(0.02f, 0.10f, ankle.y - sk.ankleH * std::cos(dip) - 0.13f * std::max(0.f, std::sin(dip)));
            qt = glm::slerp(qt, rx(-saturate(dip) * low * 0.9f), mkL);
        }
        B[L + 3] = {ankle + qf * rel(L + 3, L + 2), qf * qt};
    }

    // The trunk as arms meet it: an oval, waist to armpit, as wide as what is worn. Moves a point out sideways until it clears.
    auto beside = [&](vec3 q, float s, float r) {
        vec3 a = B[B_PELVIS].p - qPel * vec3(0, 0.06f, 0), up = B[B_CHEST].p + qCh * vec3(0, 0.10f, 0) - a;
        float t = saturate(glm::dot(q - a, up) / glm::dot(up, up));
        quat qt = glm::slerp(qPel, qCh, t); vec3 c = a + up * t, l = glm::conjugate(qt) * (q - c);
        float hx = lerpf(0.164f, fem ? 0.160f : 0.172f, t) + p.girth + r, hz = lerpf(0.112f, 0.118f, t) + p.girth + r, z = (l.z + 0.005f) / hz;
        if (std::fabs(z) >= 1.f) return q;
        float d = hx * std::sqrt(1.f - z * z) - l.x * s; // eased in, so nothing pops
        d = d > 0.02f ? d : d > -0.02f ? (d + 0.02f) * (d + 0.02f) / 0.08f : 0.f;
        return q + qt * vec3(s * d, 0, 0);
    };
    // ---- arms: swing opposite the legs
    const vec3 o3(0); const quat oq(1, 0, 0, 0);
    vec3 wrist[2]{o3, o3}; quat handQ[2]{oq, oq}; vec3 elbowPole[2]{o3, o3}; float ik[2] = {0, 0}; vec3 shoulder[2]{o3, o3}; float curl[2]{0, 0};
    quat fkU[2]{oq, oq}, fkF[2]{oq, oq};
    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        int A = i ? B_CLAV_R : B_CLAV_L;
        float lift = air * 0.12f + p.dive * 0.4f + p.handsUp * 0.25f;
        lift += (longGun ? (i ? 0.10f : 0.07f) : i ? 0.13f : 0.06f) * aim + (0.22f * p.kick.a[Kick::Up] + 0.03f * std::sin(t * 1.7f + 0.5f)) * aim;
        const float sw = std::cos(ph - 0.25f) * (i ? -1.f : 1.f); // the shoulder goes with the arm: forward and a little down, back and up
        quat qCl = qCh * rz(s * (lift - m * 0.05f * sw)) * ry(-s * m * lerpf(0.10f, 0.14f, run) * sw * (1 - aim));
        if (mkU > 0) qCl = glm::slerp(qCl, qCh * rz(s * lift) * p.mo.q[i ? 9 : 5], mkU);
        B[A] = {B[B_CHEST].p + qCh * rel(A, B_CHEST), qCl};
        shoulder[i] = B[A].p + qCl * rel(A + 1, A);
        float swingPhase = std::cos(ph - 0.25f) * (i ? -1.f : 1.f);
        // no two arms swing alike, nor two steps
        const float mine = (i ? lerpf(0.78f, 1.12f, own(14)) : lerpf(0.78f, 1.12f, own(15))) * (1.f + 0.13f * std::sin(t * (i ? 0.61f : 0.47f) + s));
        float amp = lerpf(lerpf(0.42f * swagger * mine, 0.60f * lerpf(1.f, mine, 0.5f), run), 0.88f, spr) * (p.trait == 2 ? 1.3f : 1.f) * (dir.y < 0 ? 0.6f : 1.f);
        if (hasGun && !longGun && i) amp *= 0.55f;
        float a = m * (swingPhase * amp + walk * 0.05f - run * 0.12f) + idle * 0.03f * std::sin(t * 0.9f + s) + 0.03f + 0.05f * slouch * 10.f * (1 - m) * own(9 + i);
        // the elbow gives a beat after the shoulder: the forearm is thrown, not carried
        const float whip = std::cos(ph - 0.25f - lerpf(0.75f, 0.35f, run)) * (i ? -1.f : 1.f);
        float e = 0.18f + 0.18f * own(11 + i) + m * (walk * (0.26f + 0.20f * whip) + run * (1.44f + 0.30f * whip));
        float out = 0.13f + m * lerpf(0.03f, 0.13f, run) + (fem ? -0.02f : 0.f);
        float in = m * run * (0.04f + 0.34f * smoothstepf(-0.2f, 0.9f, swingPhase)); // across the chest in front, straight back behind
        curl[i] = lerpf(0.42f, 1.15f, m * run);
        if (off > 0.02f) { a += off * (0.35f + 0.6f * std::sin(t * 10.f + s * 1.3f)); out += off * 0.75f; e += off * 0.5f; curl[i] = lerpf(curl[i], 0.15f, saturate(off)); } // arms out for balance
        out += brake * 0.16f;
        if (air > 0) { a = lerpf(a, i ? 0.25f : -0.3f, air); out = lerpf(out, 0.75f, air); e = lerpf(e, 0.7f, air); }
        if (cr > 0) { a = lerpf(a, 0.5f, cr * 0.8f); e = lerpf(e, 0.9f, cr * 0.8f); }
        if (p.trait == 1 && i && !hasGun && air < 0.1f && run < 0.3f) { a = 0.62f; e = 1.75f; in = 0.35f; curl[i] = 0.9f; }
        if (p.trait == 3 && !hasGun && run < 0.3f) { a = -0.16f + 0.04f * swingPhase * m; e = 0.62f; out = 0.24f; in = 0.3f; curl[i] = 0.3f; }
        fkU[i] = qCl * rz(s * out) * rx(-a) * ry(-s * in);
        fkF[i] = fkU[i] * rx(-e);
        quat hnd = rx(-0.08f) * rz(-s * 0.06f);
        const float arm = mkU * (p.trait == 4 ? 1 - loose * 0.5f : 1.f) * (1 - 0.8f * atRest);
        if (arm > 0) {
            const int J = i ? 9 : 5; const quat u = qCl * p.mo.q[J + 1], f = u * p.mo.q[J + 2];
            fkU[i] = glm::slerp(fkU[i], u, arm); fkF[i] = glm::slerp(fkF[i], f, arm); hnd = glm::slerp(hnd, p.mo.q[J + 3], arm * 0.8f);
        }
        if (const float mine_ = mkU * going * (p.trait == 1 && i || p.trait == 3 ? 0.f : 1.f); mine_ > 0) { // running: elbows at a right angle and clear of the ribs, driven back past the hip, fists loose
            const float hard = smoothstepf(3.4f, 5.4f, v), apart = clampf((moAnkle[1].z - moAnkle[0].z) / lerpf(0.62f, 0.86f, hard), -1.f, 1.f), beat = std::sin(apart * PI * 0.5f) * (i ? -1.f : 1.f), late = beat; // with the other leg, wherever that is
            const float swing = beat * lerpf(0.52f, 0.68f, hard) - lerpf(0.16f, 0.10f, hard), fold_ = lerpf(1.36f, 1.50f, hard) + lerpf(0.26f, 0.34f, hard) * late;
            const quat u = qCl * rz(s * 0.33f) * rx(-swing) * ry(-s * (0.04f + 0.16f * smoothstepf(-0.2f, 1.f, beat))), f = u * rx(-fold_);
            fkU[i] = glm::slerp(fkU[i], u, mine_ * 0.90f); fkF[i] = glm::slerp(fkF[i], f, mine_ * 0.90f); hnd = glm::slerp(hnd, rx(-0.05f), mine_); curl[i] = lerpf(curl[i], 1.10f, mine_);
        } else if (man > 0 && mkU > 0) { const quat out_ = qCh * rz(s * 0.07f * man * mkU) * glm::conjugate(qCh); fkU[i] = out_ * fkU[i]; fkF[i] = out_ * fkF[i]; }
        vec3 el = shoulder[i] + fkU[i] * vec3(0, -sk.upperArm, 0);
        wrist[i] = el + fkF[i] * vec3(0, -sk.foreArm, 0);
        if (p.seat <= 0) { // an arm goes round the body, never through it
            el = shoulder[i] + safeNorm(beside(el, s, 0.046f) - shoulder[i], vec3(0, -1, 0)) * sk.upperArm;
            vec3 mid2 = beside(glm::mix(el, wrist[i], 0.55f), s, 0.040f), w = beside(wrist[i], s, 0.036f);
            w = beside(el + (w - el) + (mid2 - glm::mix(el, w, 0.55f)) * 0.8f, s, 0.036f);
            w = el + safeNorm(w - el, vec3(0, -1, 0)) * sk.foreArm;
            fkU[i] = turnTo(fkU[i] * vec3(0, -1, 0), el - shoulder[i]) * fkU[i];
            fkF[i] = turnTo(fkF[i] * vec3(0, -1, 0), w - el) * fkF[i];
            wrist[i] = w;
        }
        handQ[i] = fkF[i] * hnd;
        elbowPole[i] = fkU[i] * vec3(0, 0, -1);
    }
    auto blend = [&](int i, vec3 w, quat q, vec3 pole, float k) { // move a hand toward an IK target
        if (k <= 0) return;
        wrist[i] = mixv(wrist[i], w, k); handQ[i] = glm::slerp(handQ[i], q, k);
        elbowPole[i] = mixv(elbowPole[i], pole, k); ik[i] = std::max(ik[i], k);
    };

    if (p.swim > 0) { // a crawl: reach, pull down and back under him, out by the hip and over; or sculling to stay up
        const float lay = smoothstepf(0.35f, 1.1f, v);
        for (int i = 0; i < 2; i++) {
            const float s = i ? -1.f : 1.f, a = p.stroke + (i ? PI : 0.f), over = saturate(-std::sin(a));
            const vec3 crawl = shoulder[i] + vec3(s * (0.03f + 0.14f * over), -std::sin(a) * lerpf(0.42f, 0.26f, over), std::cos(a) * 0.50f + 0.06f);
            const vec3 scull = shoulder[i] + vec3(s * (0.20f + 0.14f * std::sin(p.stroke * 1.5f)), -0.24f, 0.30f + 0.06f * std::cos(p.stroke * 1.5f));
            const vec3 along = glm::normalize(mixv(vec3(s * 0.5f, 0.f, 0.8f), vec3(0, -std::cos(a) * 0.5f - 0.25f, 0.55f + 0.45f * std::cos(a)), lay));
            blend(i, mixv(scull, crawl, lay), handRot(s, along, vec3(0, -1, 0.1f)), mixv(vec3(s * 0.6f, -0.7f, -0.4f), vec3(s * 0.7f, 0.7f, -0.1f), lay), p.swim);
            curl[i] = lerpf(curl[i], 0.12f, p.swim);
        }
    }

    if (p.trait == 4 && loose > 0 && hasGun < 0.5f) { // a hand on the hip that carries the weight
        int i = own(12) > 0.5f ? 1 : 0; float s = i ? -1.f : 1.f;
        blend(i, pel + qPel * vec3(s * 0.205f, 0.075f, -0.015f), handRot(s, vec3(-s * 0.35f, -0.35f, 0.85f), vec3(-s, -0.1f, -0.2f)), vec3(s, -0.1f, -0.75f), loose * (1 - saturate(off * 3.f)));
        curl[i] = lerpf(curl[i], 0.55f, loose);
    }

    if (p.wound > 0.01f && !(p.ground > 0.5f && p.groundKind == 0) && p.reachK[0] <= 0 && p.reachK[1] <= 0) { // one hand to the wound, the other is left for balance (or the gun)
        const int same = p.woundSide > 0 ? 0 : 1;
        const int i = hasGun > 0 ? 0 : p.woundAt == 2 || p.woundAt == 4 ? 1 - same : p.woundAt == 0 ? (int)(own(13) * 2.f) : same; const float s = i ? -1.f : 1.f, k = smoothstepf(0.f, 0.5f, p.wound) * (longGun || p.slack[i] > 0.3f || (p.woundAt == 4 && i == same) ? 0.f : 1.f);
        const Xf &pe = B[B_PELVIS], &ch = B[B_CHEST];
        const float ws = p.woundAt == 2 && p.woundSide * s > -0.3f ? -s * 0.3f : p.woundSide; // nobody can hold a shoulder with its own hand
        vec3 at = p.woundAt == 0 ? pe.p + pe.q * vec3(ws * 0.09f, 0.17f, 0.155f) : p.woundAt == 1 ? ch.p + ch.q * vec3(ws * 0.13f, 0.02f, 0.15f - 0.04f * std::fabs(ws))
                : p.woundAt == 4 ? ch.p + ch.q * vec3(p.woundSide * 0.205f, -0.03f, 0.075f)
                : p.woundAt == 2 ? ch.p + ch.q * vec3(ws * 0.17f, 0.17f, 0.10f) : pe.p + pe.q * vec3(ws > 0 ? 0.13f : -0.13f, -0.14f - 0.07f * p.stoop, 0.13f);
        blend(i, at + vec3(s * 0.07f, 0, 0.01f), handRot(s, vec3(-s, 0.12f, 0.05f), vec3(0, 0, -1)), vec3(s * 0.8f, -0.7f, -0.2f), k);
        curl[i] = lerpf(curl[i], 0.5f, k);
        const float both = p.woundAt == 0 ? p.fold : p.woundAt == 3 ? saturate(p.stoop * 2.5f - 1.5f) : 0.f; // stopped: both hands to the leg
        if (both > 0 && hasGun <= 0 && p.slack[1 - i] < 0.3f) { // the other one over it
            const float f = saturate(both * 1.6f) * k;
            blend(1 - i, at + vec3(-s * 0.05f, -0.035f, 0.045f), handRot(-s, vec3(s, 0.05f, 0.05f), vec3(0, 0, -1)), vec3(-s * 0.8f, -0.7f, -0.2f), f); curl[1 - i] = lerpf(curl[1 - i], 0.5f, f);
        }
    }

    // ---- weapon
    vec3 headP = B[B_HEAD].p;
    vec3 chestP = B[B_CHEST].p;
    float rl = p.reload >= 0 ? smoothstepf(0.f, 0.18f, p.reload) * (1 - smoothstepf(0.82f, 1.f, p.reload)) : 0.f;
    // the magazine goes home with a slap, then the slide is let go
    const float pop = p.reload >= 0 ? std::exp(-std::pow((p.reload - 0.62f) / 0.025f, 2.f)) + 0.7f * std::exp(-std::pow((p.reload - 0.80f) / 0.022f, 2.f)) : 0.f;
    Xf gun;
    if (hasGun > 0) {
        quat aimQ = rx(-p.aimPitch);
        aimQ = aimQ * ry(p.kick.a[Kick::Side] + 0.006f * std::sin(t * 1.3f) * aim) * rx(-p.kick.a[Kick::Up] + 0.006f * std::sin(t * 1.9f + 1.f) * aim); // it jumps, and it is never quite still
        const float jump = p.kick.a[Kick::Back], rise = p.kick.a[Kick::Up];
        if (longGun) {
            vec3 stock = shoulder[1] + vec3(0.045f, 0.035f, 0.02f);
            Xf aimed{stock + aimQ * vec3(0.f, 0.05f * rise, 0.27f - 0.75f * jump), aimQ};
            // low ready, muzzle down across the body; swings with the shoulders
            quat rq = qCh * ry(0.95f) * rx(0.55f) * rz(-0.25f);
            Xf ready{chestP + qCh * vec3(-0.10f, -0.05f + 0.01f * std::sin(ph * 2) * m, 0.27f), rq};
            if (cv > 0 && ck != 2) { ready.p = mixv(ready.p, chestP + qCh * vec3(-0.07f, -0.06f + (ck == 3 ? 0.05f : 0.f), 0.25f), cv); ready.q = glm::slerp(ready.q, qCh * ry(0.25f) * rx(-1.10f), cv); } // upright in front of the chest
            gun = {mixv(ready.p, aimed.p, aim), glm::slerp(ready.q, aimed.q, aim)};
            if (rl > 0) { // out of the shoulder, stock under the arm, turned over so the well can be seen
                const Xf work{chestP + qCh * vec3(-0.09f, 0.03f + 0.02f * pop, 0.29f), qCh * ry(0.42f) * rx(-0.30f - 0.16f * pop) * rz(0.55f)};
                gun = {mixv(gun.p, work.p, rl), glm::slerp(gun.q, work.q, rl)};
            }
            if (p.tuck > 0) { const Xf in{chestP + qCh * vec3(-0.08f, -0.02f, 0.24f), qCh * ry(0.30f) * rx(-0.95f)}; gun = {mixv(gun.p, in.p, p.tuck * aim), glm::slerp(gun.q, in.q, p.tuck * aim)}; }
            blend(1, gun.p + gun.q * vec3(0, -0.012f, -0.088f), gun.q * handRot(-1, vec3(0.02f, -0.30f, 1), vec3(1, 0, 0)), vec3(-0.75f, -0.8f, -0.35f), 1.f);
            vec3 fore = p.weapon == W_SMG ? vec3(0, -0.035f, 0.20f) : vec3(0, -0.03f, 0.30f);
            vec3 fd = glm::normalize(vec3(-0.75f, 0.25f, 0.55f)), pn = vec3(-0.2f, 1, 0);
            vec3 lw = gun.p + gun.q * (fore - fd * 0.085f - vec3(0, 0.03f, 0));
            blend(0, lw, gun.q * handRot(1, fd, pn), vec3(0.35f, -1, 0.05f), 1.f);
            curl[0] = 0.95f; curl[1] = 1.35f;
        } else {
            Xf aimed{headP + vec3(-0.015f, 0.010f, 0) + aimQ * vec3(0, -0.050f + 0.34f * rise, 0.52f - 1.15f * jump), aimQ};
            Xf low; // hangs from the right hand
            low.q = handQ[1] * rx(PI * 0.5f);
            low.p = wrist[1] + handQ[1] * vec3(0, -0.088f, 0.012f);
            if (rl > 0) { // in to the chest, canted, muzzle up a little
                const Xf work{chestP + qCh * vec3(-0.055f, 0.13f + 0.02f * pop, 0.30f), qCh * ry(0.38f) * rx(-0.38f - 0.20f * pop) * rz(0.60f)};
                aimed = {mixv(aimed.p, work.p, rl), glm::slerp(aimed.q, work.q, rl)};
            }
            if (p.tuck > 0) { const Xf in{chestP + qCh * vec3(-0.03f, 0.12f, 0.24f), qCh * rx(-0.95f)}; aimed = {mixv(aimed.p, in.p, p.tuck), glm::slerp(aimed.q, in.q, p.tuck)}; }
            float k = std::max(aim, rl);
            if (cv > 0 && ck != 2) { // both hands on it, muzzle up: by the cheek at a corner, before the chest otherwise
                Xf hide{chestP + qCh * vec3(ck == 3 ? cs * 0.05f - 0.02f : -0.02f, ck == 3 ? 0.13f : 0.02f, 0.25f), qCh * rx(-1.20f)};
                const float hk = cv * (1 - aim) * (1 - rl);
                aimed.p = mixv(aimed.p, hide.p, hk); aimed.q = glm::slerp(aimed.q, hide.q, hk); k = std::max(k, cv);
            }
            gun = {mixv(low.p, aimed.p, k), glm::slerp(low.q, aimed.q, k)};
            blend(1, gun.p + gun.q * vec3(0, -0.012f, -0.088f), gun.q * handRot(-1, vec3(0.05f, -0.18f, 1), vec3(1, 0, 0)), vec3(-0.32f, -1, -0.1f), k);
            blend(0, gun.p + gun.q * vec3(0.048f, -0.05f, -0.078f), gun.q * handRot(1, vec3(-0.45f, -0.15f, 1), vec3(-1, 0.1f, -0.35f)), vec3(0.38f, -1, -0.1f), k);
            curl[1] = 1.35f; curl[0] = lerpf(curl[0], 1.2f, k);
        }
        if (rl > 0) { // left hand: down to the belt for a magazine and back up
            const float down = smoothstepf(0.14f, 0.34f, p.reload) * (1 - smoothstepf(0.42f, 0.60f, p.reload)), trip = down, rack = smoothstepf(0.65f, 0.72f, p.reload) * (1 - smoothstepf(0.80f, 0.88f, p.reload)), pull = smoothstepf(0.72f, 0.785f, p.reload);
            vec3 belt = B[B_PELVIS].p + qPel * vec3(0.17f, 0.10f, 0.10f);
            vec3 mag = gun.p + gun.q * vec3(0.0f, -0.17f, p.weapon == W_PISTOL ? -0.05f : 0.06f);
            const vec3 arc = qPel * vec3(0.10f, 0.f, 0.07f) * (4.f * trip * (1 - trip)); // swings round the hip, not through it
            const vec3 slide = gun.p + gun.q * vec3(0.035f, 0.085f, (p.weapon == W_PISTOL ? 0.03f : 0.12f) - 0.09f * pull);
            blend(0, mixv(mixv(mag, belt, trip) + arc, slide, rack), glm::slerp(gun.q * handRot(1, vec3(-0.3f, 1, 0.2f), vec3(-1, 0, 0)), qPel * handRot(1, vec3(0, -1, 0.1f), vec3(-1, 0, 0)), trip), vec3(0.6f, -0.7f, -0.6f), rl);
        }
    } else {
        gun.q = handQ[1] * rx(PI * 0.5f);
        gun.p = wrist[1] + handQ[1] * vec3(0, -0.085f, 0.0f);
    }

    if (cv > 0) {
        if (ck == 2) { if (!longGun) { blend(0, vec3(0.20f, 0.70f, 0.42f), handRot(1, vec3(-0.1f, 0.75f, 0.65f), vec3(-0.1f, -0.5f, 0.8f)), vec3(0.8f, -0.8f, -0.2f), cv * (1 - aim) * (1 - rl)); curl[0] = lerpf(curl[0], 0.15f, cv * (1 - aim)); } }
        else if (hasGun <= 0) for (int i = 0; i < 2; i++) { // empty hands: on the knees, or flat on the wall
            float s = i ? -1.f : 1.f;
            if (ck == 0) blend(i, vec3(s * 0.15f, 0.55f, 0.20f), handRot(s, vec3(0, -0.4f, 1), vec3(0, -1, 0)), vec3(s * 0.7f, -0.6f, -0.3f), cv * (1 - m));
            else blend(i, pel + vec3(s * 0.30f, 0.02f, -0.06f), handRot(s, vec3(s * 0.3f, -1, 0), vec3(0, 0, -1)), vec3(s, -0.2f, 0.3f), cv);
            curl[i] = lerpf(curl[i], 0.12f, cv);
        }
    }

    if (p.seat > 0) {
        for (int i = 0; i < 2; i++) {
            float s = i ? -1.f : 1.f;
            if (p.driving) { // ten to two on a wheel that leans away; the hands go round with it
                float a = PI * 0.5f - s * 1.12f + clampf(p.steer, -1.f, 1.f) * 0.75f; // from the driver's left, over the top
                vec3 c(0, 0.30f, 0.44f); quat tilt = rx(-1.12f);
                vec3 out = tilt * vec3(std::cos(a), 0, std::sin(a)), along = tilt * vec3(-std::sin(a), 0, std::cos(a)) * s, axis = tilt * vec3(0, 1, 0);
                // the palm lies on the outside of the rim, the fingers go round behind it and the thumb points along it, to the top
                vec3 f = glm::normalize(-axis * 0.90f + along * 0.26f + out * 0.16f), n = safeNorm(-out - f * glm::dot(-out, f), vec3(0, -1, 0));
                vec3 rim = c + out * 0.178f;
                blend(i, rim - f * 0.074f - n * 0.029f, handRot(s, f, n), vec3(s * 0.55f, -1.f, -0.25f), 1.f);
                curl[i] = 1.5f;
            } else { blend(i, vec3(s * 0.13f, 0.10f, 0.33f), handRot(s, vec3(-s * 0.15f, -0.25f, 1.f), vec3(0, -1, 0)), vec3(s * 0.7f, -0.8f, -0.5f), 1.f); curl[i] = 0.35f; }
        }
    }

    // ---- bare hands
    const float smart = p.reelKind && hasGun <= 0 && p.seat <= 0 ? smoothstepf(0.18f, 0.34f, p.reelT) * (1 - smoothstepf(0.65f, 1.f, p.reelT)) * (1 - gnd) * (1 - saturate(p.handsUp)) : 0.f; // a hand to the face afterwards
    if ((brawl > 0 || smart > 0) && hasGun <= 0) {
        const float bob = 0.012f * std::sin(t * 2.6f); const int K = p.strike;
        for (int i = 0; i < 2; i++) {
            const float s = i ? -1.f : 1.f; const bool mine = blow.side == (int)s;
            // hanging ready in front of him, the forward hand further out and higher
            vec3 at = chestP + qCh * (i ? vec3(-0.115f, 0.015f - bob, 0.235f) : vec3(0.105f, 0.075f + bob, 0.325f)), dir = vec3(-s * 0.35f, 0.62f, 0.75f), palm = vec3(-s, 0.1f, -0.2f), pole = vec3(s * 0.65f, -1.f, -0.25f); float c = 1.35f;
            if (shield > 0) { at = mixv(at, headP + qHead * vec3(s * 0.085f, -0.035f, 0.185f), shield); dir = mixv(dir, vec3(-s * 0.12f, 1.f, 0.10f), shield); palm = mixv(palm, vec3(-s * 0.3f, 0, -1.f), shield); pole = mixv(pole, vec3(s * 0.35f, -1.f, 0.35f), shield); }
            if (K == ST_KNEE) { // both hands behind the head, and down with it
                const float g = blow.hands; at = mixv(at, vec3(s * 0.085f, lerpf(1.46f, 1.20f, blow.out), lerpf(0.50f, 0.40f, blow.out)), g); dir = mixv(dir, vec3(-s * 0.45f, 0.35f, 0.8f), g); palm = mixv(palm, vec3(-s, -0.5f, -0.2f), g); pole = mixv(pole, vec3(s, -0.7f, 0.f), g); c = lerpf(c, 0.75f, g);
            } else if (K == ST_SHOVE) {
                const vec3 in = chestP + qCh * vec3(s * 0.13f, 0.04f, 0.17f), push = vec3(s * 0.13f, 1.30f, 0.66f); const float g = blow.hands;
                at = mixv(at, mixv(in, push, blow.out), g); dir = mixv(dir, vec3(0, 1.f, 0.25f), g); palm = mixv(palm, vec3(0, -0.1f, 1.f), g); c = lerpf(c, 0.15f, g);
            } else if (K == ST_KICK || K == ST_STOMP) { at += qCh * vec3(s * 0.10f, 0.03f, -0.05f) * blow.leg; } // arms out a little, for balance
            else if (K && mine) {
                vec3 wind, to; const vec3 sh = shoulder[i];
                switch (K) {
                case ST_JAB: wind = at + qCh * vec3(0, 0.05f, -0.05f); to = vec3(s * 0.015f, headP.y - 0.03f, chestP.z + 0.62f); break;
                case ST_CROSS: wind = sh + qCh * vec3(s * 0.07f, -0.10f, -0.04f); to = vec3(s * 0.01f, headP.y - 0.02f, chestP.z + 0.66f); break;
                case ST_HOOK: wind = sh + qCh * vec3(s * 0.24f, -0.10f, 0.02f); to = vec3(-s * 0.09f, headP.y - 0.02f, chestP.z + 0.48f); break;
                case ST_BODY: wind = sh + qCh * vec3(s * 0.12f, -0.34f, -0.02f); to = vec3(-s * 0.01f, 1.10f, chestP.z + 0.50f); break;
                default: wind = sh + qCh * vec3(s * 0.08f, 0.16f, -0.02f); to = vec3(0, 0.82f, chestP.z + 0.40f); break; // ST_LOW: down at somebody
                }
                if (p.strikeAt.z > 0) to = p.strikeAt; // that is where the knuckles go; the wrist stays short of it
                const vec3 way = safeNorm(to - sh, vec3(0, 0, 1)); if (p.strikeAt.z > 0) to -= way * 0.09f;
                const float sweep = K == ST_HOOK ? 0.24f : K == ST_BODY ? 0.10f : 0.02f; const vec3 fist = mixv(wind, to, blow.out) + vec3(s * sweep, K == ST_LOW ? 0.10f : 0.f, 0) * std::sin(PI * saturate(blow.out)) * (blow.drawn > 0 ? 1.f : 0.35f);
                const float g = std::max(blow.out, blow.drawn);
                at = mixv(at, fist, g); dir = mixv(dir, K == ST_HOOK ? vec3(-s * 0.85f, 0.f, 0.6f) : way, g); palm = mixv(palm, K == ST_BODY ? vec3(-s * 0.3f, 1.f, 0) : vec3(0, -1.f, 0), g); pole = mixv(pole, K == ST_HOOK ? vec3(s, 0.25f, -0.4f) : vec3(s * 0.7f, -0.8f, -0.4f), g); c = 1.55f;
            } else if (K) { at = mixv(at, chestP + qCh * vec3(s * 0.10f, 0.22f, 0.21f), blow.hands * 0.8f); dir = mixv(dir, vec3(-s * 0.25f, 1.f, 0.25f), blow.hands * 0.8f); } // the other one stays home
            if (jar > 0) { at += qCh * vec3(s * 0.16f, back2 ? 0.02f : 0.06f, 0.05f) * jar; c = lerpf(c, 0.5f, jar); }
            const float sore2 = s == p.reelSide ? smart : 0.f; if (sore2 > 0) { at = mixv(at, headP + qHead * vec3(s * 0.085f, -0.03f, 0.10f), sore2); dir = mixv(dir, vec3(-s * 0.3f, 1.f, -0.1f), sore2); palm = mixv(palm, vec3(-s * 0.7f, 0, -0.7f), sore2); c = lerpf(c, 0.35f, sore2); }
            const float k = std::max(brawl, sore2); blend(i, at, handRot(s, dir, palm), pole, k); curl[i] = lerpf(curl[i], c, k);
        }
    }
    if (p.strike == ST_WHIP && hasGun > 0 && !longGun && brawl > 0) { // the pistol, brought down on somebody
        const vec3 sh = shoulder[1], wind = sh + qCh * vec3(-0.17f, 0.30f, -0.03f); vec3 to = p.strikeAt.z > 0 ? p.strikeAt : vec3(-0.01f, headP.y - 0.03f, chestP.z + 0.56f); to -= safeNorm(to - sh, vec3(0, 0, 1)) * 0.12f;
        const float g = std::max(blow.out, blow.drawn) * brawl; const vec3 at = mixv(wind, to, blow.out) + vec3(-0.05f, 0.13f, 0) * std::sin(PI * saturate(blow.out)) * (blow.drawn > 0 ? 1.f : 0.3f);
        blend(1, at, handRot(-1, mixv(vec3(0.1f, 1.f, -0.35f), vec3(0.15f, 0.25f, 1.f), blow.out), mixv(vec3(0.3f, 0.2f, 1.f), vec3(0.2f, -1.f, 0.2f), blow.out)), vec3(-1.f, -0.2f, -0.35f), g); curl[1] = 1.35f;
        blend(0, chestP + qCh * vec3(0.13f, 0.12f, 0.27f), handRot(1, vec3(-0.3f, 0.9f, 0.5f), vec3(-0.6f, 0, -0.5f)), vec3(0.6f, -1, 0), blow.hands * brawl); curl[0] = lerpf(curl[0], 0.8f, blow.hands * brawl);
        gun.q = glm::slerp(gun.q, handQ[1] * rx(PI * 0.5f), g); gun.p = mixv(gun.p, wrist[1] + handQ[1] * vec3(0, -0.088f, 0.012f), g);
    }
    // ---- punches and throws
    if (guard > 0 && !throwing) {
        int hitI = ps < 0 ? 1 : 0, offI = 1 - hitI;
        vec3 fistF = vec3(-ps * 0.30f, -0.05f, 1);
        vec3 rest = chestP + qCh * vec3(ps * 0.14f, 0.20f, 0.24f);
        vec3 out = vec3(ps * 0.02f, headP.y - 0.02f, chestP.z + 0.66f);
        blend(hitI, mixv(rest, out, punchK), handRot(ps, fistF, mixv(vec3(-ps, 0, 0), vec3(0, -1, 0), punchK)), vec3(ps * 0.8f, -0.8f, -0.4f), guard);
        blend(offI, chestP + qCh * vec3(-ps * 0.11f, 0.24f, 0.22f), handRot(-ps, vec3(ps * 0.2f, 0.9f, 0.3f), vec3(ps, 0, -0.3f)), vec3(-ps * 0.6f, -1, 0), guard);
        curl[0] = curl[1] = lerpf(curl[0], 1.5f, guard);
    } else if (guard > 0) {
        float k = smoothstepf(0.25f, 0.6f, p.punch);
        vec3 wind = shoulder[1] + vec3(-0.12f, 0.22f, -0.28f), rel2 = shoulder[1] + vec3(0.05f, 0.22f, 0.45f);
        vec3 over = mixv(wind, rel2, k) + vec3(0, 0.18f * std::sin(k * PI), 0);
        blend(1, over, handRot(-1, mixv(vec3(0, 0.8f, -0.6f), vec3(0, 0.1f, 1), k), mixv(vec3(0, 0.5f, 1), vec3(0, -1, 0.1f), k)), vec3(-1, 0.1f, -0.3f), guard);
        curl[1] = lerpf(1.3f, 0.2f, k);
        gun.q = handQ[1] * rx(PI * 0.5f); gun.p = wrist[1] + handQ[1] * vec3(0.03f, -0.085f, 0);
    }
    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        if (p.handsUp > 0) { blend(i, headP + qHead * vec3(s * 0.15f, 0.13f, -0.04f), handRot(s, vec3(-s * 0.55f, 0.8f, -0.2f), vec3(-s * 0.4f, -0.3f, 0.1f)), vec3(s, 0.05f, 0.1f), p.handsUp); curl[i] = lerpf(curl[i], 0.2f, p.handsUp); }
        if (gnd > 0) {
            if (fours) { blend(i, vec3(s * 0.21f, 0.085f, B[B_CHEST].p.z + 0.12f), handRot(s, vec3(s * 0.15f, 0.05f, 1), vec3(0, -1, 0)), vec3(s * 0.6f, 0.1f, -1.f), gnd); curl[i] = lerpf(curl[i], 0.1f, gnd); }
            else if (s == gs) { blend(i, vec3(s * 0.33f, 0.085f, -0.20f), handRot(s, vec3(s, 0.05f, -0.3f), vec3(0, -1, 0)), vec3(s * 0.3f, 0.2f, -1.f), gnd); curl[i] = lerpf(curl[i], 0.1f, gnd); }
            else if (p.wound <= 0.05f) { blend(i, vec3(s * 0.16f, 0.50f, 0.30f), handRot(s, vec3(0, -0.3f, 1), vec3(0, -1, 0)), vec3(s * 0.7f, -0.6f, -0.3f), gnd); }
        }
        if (p.reachK[i] > 0) {
            vec3 d = safeNorm(p.reach[i] - shoulder[i], vec3(0, 0, 1));
            blend(i, p.reach[i] - d * 0.085f, handRot(s, d, vec3(-s * 0.5f, -0.6f, 0.3f)), vec3(s * 0.6f, -1.f, -0.2f), p.reachK[i]); curl[i] = lerpf(curl[i], 0.9f, p.reachK[i]);
        }
        if (p.dive > 0) { blend(i, headP + vec3(s * 0.17f, 0.34f, 0.16f), handRot(s, vec3(-s * 0.1f, 1, 0.2f), vec3(-s * 0.7f, 0, 0.7f)), vec3(s, -0.1f, 0), p.dive); curl[i] = lerpf(curl[i], 0.35f, p.dive); }
    }

    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        int A = i ? B_CLAV_R : B_CLAV_L;
        vec3 el; quat qu, qf;
        vec3 w = wrist[i];
        if (ik[i] > 0) {
            el = solveLimb(shoulder[i], w, sk.upperArm, sk.foreArm, elbowPole[i]);
            vec3 ax = safeNorm(w - shoulder[i], vec3(0, -1, 0));
            vec3 tip = safeNorm(elbowPole[i] - ax * glm::dot(elbowPole[i], ax), vec3(0, 0, -1));
            qu = limbRot(glm::normalize(el - shoulder[i]), -tip);
            qf = limbRot(glm::normalize(w - el), -tip);
        } else {
            qu = fkU[i]; qf = fkF[i];
            el = shoulder[i] + qu * vec3(0, -sk.upperArm, 0);
        }
        if (p.slack[i] > 0) { // no strength in it: it swings where the shoulder takes it
            const quat hang = rz(s * 0.11f) * rx(leanF * 0.3f), lower = hang * rx(-0.22f);
            qu = glm::slerp(qu, hang, p.slack[i]); qf = glm::slerp(qf, lower, p.slack[i]);
            el = shoulder[i] + qu * vec3(0, -sk.upperArm, 0); w = el + qf * vec3(0, -sk.foreArm, 0);
            handQ[i] = glm::slerp(handQ[i], lower, p.slack[i]); curl[i] = lerpf(curl[i], hasGun > 0 && i ? 0.9f : 0.35f, p.slack[i]);
            if (i && hasGun > 0) { gun.q = glm::slerp(gun.q, handQ[1] * rx(PI * 0.5f), p.slack[1]); gun.p = mixv(gun.p, w + handQ[1] * vec3(0.03f, -0.085f, 0), p.slack[1]); }
        }
        B[A + 1] = {shoulder[i], qu};
        // the forearm's roll follows the hand: half way at its middle, fully at the wrist
        vec3 fdir = glm::normalize(w - el);
        quat qt = limbRot(fdir, handQ[i] * vec3(0, 0, 1));
        if (glm::dot(qt, qf) < 0) qt = -qt;
        B[A + 2] = {el, glm::slerp(qf, qt, 0.25f)};
        B[A + 3] = {el + fdir * (sk.foreArm * 0.5f), glm::slerp(qf, qt, 0.85f)};
        quat qh = handQ[i];
        B[A + 4] = {w, qh};
        float c = curl[i];
        // fingers fold toward the palm (-s,0,0)
        quat f1 = qh * rz(-s * c * 0.85f), f2 = f1 * rz(-s * c * 0.95f);
        vec3 b1 = sk.bind[A + 5].p - sk.bind[A + 4].p, b2 = sk.bind[A + 6].p - sk.bind[A + 5].p, b3 = sk.bind[A + 7].p - sk.bind[A + 4].p;
        quat inv = glm::conjugate(sk.bind[A + 4].q);
        vec3 p1 = w + qh * (inv * b1);
        B[A + 5] = {p1, f1};
        B[A + 6] = {p1 + f1 * (inv * b2), f2};
        B[A + 7] = {w + qh * (inv * b3), qh * rz(-s * std::min(c, 1.f) * 0.45f) * rx(std::min(c, 1.f) * 0.25f)};
    }
    o.gun = gun;
    applyJolts(p.jolts, o);
}

vec3 humanMuzzle(const mat4& root, const Skeleton& sk, const HumanPose& p) {
    BonePose bp; solveHuman(sk, p, bp);
    return vec3(root * vec4(bp.gun.p + bp.gun.q * vec3(0, 0.05f, muzzleLength(p.weapon)), 1.f));
}
