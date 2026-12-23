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
        [] { Skeleton s{0.168f, 1.430f, 0.092f, 0.925f, 0.285f, 0.255f, 0.43f, 0.415f, 0.083f, 0.97f, 1.07f, 1.23f, 1.50f, 1.585f, 0.75f, 0.10f, {}}; s.build(); return s; }(),
        [] { Skeleton s{0.144f, 1.420f, 0.096f, 0.925f, 0.27f, 0.24f, 0.43f, 0.415f, 0.083f, 0.97f, 1.07f, 1.23f, 1.495f, 1.585f, 0.75f, 0.10f, {}}; s.build(); return s; }()};
    return both[female];
}

float strideLength(float v) {
    if (v < 1.3f) return lerpf(0.62f, 1.38f, v / 1.3f);
    return 1.38f + 0.40f * (v - 1.3f) - 0.010f * (v - 1.3f) * (v - 1.3f);
}

void HumanPose::advance(float dt, vec3 vel, float yaw) {
    if (dt <= 0) return;
    vec2 f(std::sin(yaw), std::cos(yaw));
    vec2 v(vel.x, vel.z);
    vec2 local(v.x * f.y - v.y * f.x, glm::dot(v, f));
    float hs = glm::length(local);
    if (hs > 9.f) local *= 9.f / hs;
    vec2 before = move;
    move += (local - move) * expDecay(14.f, dt);
    speed = glm::length(move);
    vec2 acc = (move - before) / dt;
    accel += (glm::clamp(acc, vec2(-9.f), vec2(9.f)) - accel) * expDecay(7.f, dt);
    phase += speed * dt * 2.f * PI / strideLength(speed);
    if (phase > 2000.f * PI) phase -= 2000.f * PI;
    float turn = hasYaw ? clampf(wrapAngle(yaw - lastYaw) / dt, -5.f, 5.f) : 0.f;
    lastYaw = yaw; hasYaw = true;
    bank += (turn * speed * 0.012f - bank) * expDecay(8.f, dt);
    if (wasAir > 0.55f && airborne < wasAir - 1e-4f) land = std::max(land, 1.f);
    wasAir = airborne;
    land *= std::exp(-7.f * dt);
    recoil *= std::exp(-16.f * dt);
    hit *= std::exp(-7.f * dt);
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

void solveHuman(const Skeleton& sk, const HumanPose& p, BonePose& o) {
    const float TAU = 2.f * PI;
    float v = glm::length(p.move);
    vec2 dir = v > 0.05f ? p.move / v : vec2(0, 1);
    float air = p.airborne, cr = p.crouch;
    float m = smoothstepf(0.08f, 0.7f, v) * (1 - air) * (1 - p.dive);
    float run = smoothstepf(2.3f, 4.8f, v), spr = smoothstepf(5.6f, 7.4f, v), walk = 1 - run;
    float duty = lerpf(lerpf(0.62f, 0.37f, run), 0.28f, spr);
    float S = std::min(strideLength(v) * duty, 1.02f);
    float ph = p.phase, mid = ph - PI * duty;     // mid: 0 when the right leg is halfway through its stance
    float t = p.time + p.seed * 7.f;
    float idle = (1 - m) * (1 - air) * (1 - p.dive);
    float back = dir.y < -0.2f ? 1.f : 0.f;
    bool fem = sk.shoulderX < 0.165f;
    float sway = fem ? 1.5f : 1.f;

    // ---- pelvis
    float bob = m * (walk * 0.014f * std::cos(2 * mid) - run * 0.032f * std::cos(2 * mid));
    float drop = 0.004f + m * lerpf(0.028f, 0.065f, run) + idle * 0.006f;
    float shift = idle * 0.022f * std::sin(t * 0.33f + p.seed) * (1 - cr) - std::cos(mid) * 0.020f * m * walk * sway;
    vec3 pel(shift, sk.pelvisY - drop + bob - cr * 0.43f - p.land * 0.15f, -cr * 0.05f);
    float yawP = m * std::cos(ph) * lerpf(0.09f, 0.14f, run) * (back > 0 ? -1.f : 1.f);
    float rollP = -m * std::cos(mid) * lerpf(0.045f, 0.03f, run) * sway + idle * 0.03f * std::sin(t * 0.33f + p.seed);
    float leanF = m * (run * 0.10f + spr * 0.13f) * dir.y + clampf(p.accel.y * 0.022f, -0.16f, 0.2f);
    float leanS = clampf(p.accel.x * 0.02f, -0.15f, 0.15f) + p.bank;
    float breathe = std::sin(t * 1.7f);
    float bend = cr * 0.55f + p.land * 0.22f + air * 0.08f;
    quat qPel = ry(yawP) * rz(rollP - leanS * 0.5f) * rx(leanF * 0.5f + bend * 0.4f);
    // aiming turns the shoulders: a long gun side-on, a pistol square
    bool longGun = p.weapon == W_SHOTGUN || p.weapon == W_RIFLE || p.weapon == W_SMG;
    float hasGun = p.weapon >= W_PISTOL && p.weapon <= W_RIFLE ? 1.f : 0.f;
    float aim = p.aim * hasGun;
    float punchK = p.punch > 0 ? std::sin(saturate(p.punch * 1.15f) * PI) : 0.f;
    float guard = p.punch > 0 ? smoothstepf(0.f, 0.15f, p.punch) * (1 - smoothstepf(0.75f, 1.f, p.punch)) : 0.f;
    bool throwing = p.weapon == W_GRENADE;
    float ps = throwing || p.punchArm == 0 ? -1.f : 1.f; // which side punches
    float yawC = -yawP * 1.25f + (longGun ? -0.42f * aim : 0.f) - ps * punchK * 0.55f + p.hit * 0.25f * std::sin(p.seed * 9.f);
    float pitchC = leanF * 0.25f + bend * 0.35f + breathe * 0.008f - aim * p.aimPitch * 0.22f - p.hit * 0.22f + punchK * 0.10f - p.recoil * 0.05f * aim;
    quat qSp = qPel * ry(yawC * 0.45f) * rx(leanF * 0.25f + bend * 0.35f) * rz((-rollP * 0.8f - leanS * 0.25f));
    quat qCh = qSp * ry(yawC * 0.55f) * rx(pitchC) * rz(-rollP * 0.6f);

    Xf* B = o.b;
    auto rel = [&](int child, int parent) { return sk.bind[child].p - sk.bind[parent].p; };
    B[B_PELVIS] = {pel, qPel};
    B[B_SPINE] = {pel + qPel * rel(B_SPINE, B_PELVIS), qSp};
    B[B_CHEST] = {B[B_SPINE].p + qSp * rel(B_CHEST, B_SPINE), qCh};

    // ---- head: steadier than the body, looks where it is told
    float glance = idle * (1 - aim) * 0.5f * std::sin(t * 0.21f + 1.3f) * smoothstepf(0.2f, 0.7f, std::sin(t * 0.47f));
    float ly = clampf(p.lookYaw + glance, -1.2f, 1.2f), lp = p.lookPitch + aim * p.aimPitch * 0.75f;
    if (p.trait == 1 && aim < 0.1f && run < 0.5f) lp -= 0.42f * (1 - air);
    quat qLook = ry(ly) * rx(-lp + m * run * 0.06f + p.dive * -1.1f) * rz(-0.25f * leanS + (longGun ? 0.10f * aim : 0.f));
    quat qHead = glm::slerp(qCh, qLook, 0.86f);
    quat qNeck = glm::slerp(qCh, qHead, 0.45f);
    B[B_NECK] = {B[B_CHEST].p + qCh * rel(B_NECK, B_CHEST), qNeck};
    B[B_HEAD] = {B[B_NECK].p + qNeck * rel(B_HEAD, B_NECK), qHead};

    // ---- legs
    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        int L = i ? B_THIGH_R : B_THIGH_L;
        float u = ph / TAU + (i ? 0.f : 0.5f);
        u -= std::floor(u);
        float along, lift = 0, pitch; // pitch + = heel up
        float strike = lerpf(-0.32f, -0.08f, run), push = lerpf(0.62f, 0.85f, run);
        if (u < duty) {
            float k = u / duty;
            along = S * (0.5f - k);
            pitch = k < 0.16f ? strike * (1 - k / 0.16f) : (k > 0.55f ? push * smoothstepf(0.f, 1.f, (k - 0.55f) / 0.45f) : 0.f);
        } else {
            float w = (u - duty) / (1 - duty);
            float e = w * w * (3 - 2 * w);
            along = S * (-0.5f + lerpf(w, e, 0.75f));
            float hump = std::sin(PI * std::pow(w, 0.8f));
            lift = hump * lerpf(0.045f, lerpf(0.30f, 0.44f, spr), run);
            float tail = push + run * 0.6f * std::sin(PI * std::min(1.f, w * 1.6f));
            pitch = lerpf(tail, strike, smoothstepf(0.05f, 0.9f, w));
        }
        along -= run * 0.07f;
        // rolling over the toe / heel moves the ankle
        float c = std::cos(pitch), sn = std::sin(pitch), h = sk.ankleH;
        vec2 pivot = pitch > 0 ? vec2(0.13f, h - 0.025f) : vec2(-0.06f, h);
        // ankle relative to the pivot is (z = -pivot.x, y = pivot.y); rotate about +x by pitch
        float ay = pivot.y * c + pivot.x * sn, az = pivot.y * sn - pivot.x * c;
        float rise = ay - pivot.y, fwd = az + pivot.x;
        float width = lerpf(sk.hipX * 1.05f, lerpf(0.075f, 0.045f, run), m * std::fabs(dir.y));
        vec3 gait(s * width + dir.x * along, h + lift + rise, dir.y * along + (dir.y < 0 ? fwd * 0.5f : fwd));
        vec3 stand(s * 0.115f, h, i ? 0.045f : -0.035f);
        float standPitch = 0, footYaw = s * lerpf(0.17f, 0.06f, m);
        // crouch: right foot planted ahead, left knee down with the heel up
        vec3 low = i ? vec3(-0.13f, h, 0.24f) : vec3(0.12f, h + 0.085f, -0.24f);
        float lowPitch = i ? 0.f : 0.85f;
        stand = mixv(stand, low, cr); standPitch = lowPitch * cr;
        // feet spread to brace while aiming
        if (aim > 0) stand = mixv(stand, i ? vec3(-0.15f, h, -0.10f) : vec3(0.13f, h, 0.14f), aim * (1 - cr));
        vec3 ankle = mixv(stand, gait, m);
        float fp = lerpf(standPitch, pitch, m);
        if (air > 0) {
            vec3 tuck = pel + (i ? vec3(-0.10f, -0.56f, 0.20f) : vec3(0.10f, -0.76f, -0.16f));
            ankle = mixv(ankle, tuck, air); fp = lerpf(fp, i ? 0.35f : 0.75f, air);
        }
        if (p.dive > 0) { ankle = mixv(ankle, pel + vec3(s * 0.12f, i ? -0.84f : -0.80f, i ? -0.04f : -0.16f), p.dive); fp = lerpf(fp, 1.2f, p.dive); }
        vec3 hip = pel + qPel * rel(L, B_PELVIS);
        vec3 pole = qPel * vec3(s * (0.07f + cr * 0.30f), 0, 1.f);
        if (cr > 0 && i == 0) pole = mixv(pole, vec3(0.25f, -0.9f, 0.8f), cr * (1 - m));
        vec3 knee = solveLimb(hip, ankle, sk.thigh, sk.shin, pole);
        vec3 front = glm::cross(glm::cross(ankle - hip, pole), ankle - hip);
        front = safeNorm(front, pole);
        B[L] = {hip, limbRot(glm::normalize(knee - hip), front)};
        B[L + 1] = {knee, limbRot(glm::normalize(ankle - knee), front)};
        quat qf = ry(footYaw) * rx(fp);
        B[L + 2] = {ankle, qf};
        // toes stay flat while the heel comes up
        float toe = u < duty ? -saturate(fp) * 0.85f * m : -saturate(fp) * 0.3f * m;
        toe -= saturate(standPitch) * 0.9f * (1 - m) * (1 - air);
        B[L + 3] = {ankle + qf * rel(L + 3, L + 2), qf * rx(toe)};
    }

    // ---- arms: swing opposite the legs
    vec3 wrist[2]; quat handQ[2]; vec3 elbowPole[2]; float ik[2] = {0, 0}; vec3 shoulder[2]; float curl[2];
    quat fkU[2], fkF[2];
    for (int i = 0; i < 2; i++) {
        float s = i ? -1.f : 1.f;
        int A = i ? B_CLAV_R : B_CLAV_L;
        float lift = air * 0.12f + p.dive * 0.4f + p.handsUp * 0.25f;
        if (longGun) lift += (i ? 0.03f : 0.05f) * aim;
        quat qCl = qCh * rz(s * lift);
        B[A] = {B[B_CHEST].p + qCh * rel(A, B_CHEST), qCl};
        shoulder[i] = B[A].p + qCl * rel(A + 1, A);
        float swingPhase = std::cos(ph - 0.25f) * (i ? -1.f : 1.f);
        float amp = lerpf(0.36f, 0.78f, run) * (p.trait == 2 ? 1.3f : 1.f) * (dir.y < 0 ? 0.6f : 1.f);
        if (hasGun && !longGun && i) amp *= 0.55f;
        float a = m * (swingPhase * amp - run * 0.10f) + idle * 0.03f * std::sin(t * 0.9f + s) + 0.03f;
        float e = 0.20f + m * (walk * (0.18f + 0.16f * swingPhase) + run * (1.25f + 0.25f * swingPhase));
        float out = 0.10f + m * run * 0.08f + (fem ? -0.02f : 0.f);
        float in = m * run * 0.35f;
        curl[i] = lerpf(0.42f, 1.15f, m * run);
        if (air > 0) { a = lerpf(a, i ? 0.25f : -0.3f, air); out = lerpf(out, 0.75f, air); e = lerpf(e, 0.7f, air); }
        if (cr > 0) { a = lerpf(a, 0.5f, cr * 0.8f); e = lerpf(e, 0.9f, cr * 0.8f); }
        if (p.trait == 1 && i && !hasGun && air < 0.1f && run < 0.3f) { a = 0.62f; e = 1.75f; in = 0.35f; curl[i] = 0.9f; }
        if (p.trait == 3 && !hasGun && run < 0.3f) { a = -0.16f + 0.04f * swingPhase * m; e = 0.62f; out = 0.24f; in = 0.3f; curl[i] = 0.3f; }
        fkU[i] = qCl * rz(s * out) * rx(-a) * ry(-s * in);
        fkF[i] = fkU[i] * rx(-e);
        vec3 el = shoulder[i] + fkU[i] * vec3(0, -sk.upperArm, 0);
        wrist[i] = el + fkF[i] * vec3(0, -sk.foreArm, 0);
        handQ[i] = fkF[i] * rx(-0.08f) * rz(-s * 0.06f);
        elbowPole[i] = fkU[i] * vec3(0, 0, -1);
    }
    auto blend = [&](int i, vec3 w, quat q, vec3 pole, float k) { // move a hand toward an IK target
        if (k <= 0) return;
        wrist[i] = mixv(wrist[i], w, k); handQ[i] = glm::slerp(handQ[i], q, k);
        elbowPole[i] = mixv(elbowPole[i], pole, k); ik[i] = std::max(ik[i], k);
    };

    // ---- weapon
    vec3 headP = B[B_HEAD].p;
    vec3 chestP = B[B_CHEST].p;
    float rl = p.reload >= 0 ? smoothstepf(0.f, 0.18f, p.reload) * (1 - smoothstepf(0.82f, 1.f, p.reload)) : 0.f;
    Xf gun;
    if (hasGun > 0) {
        quat aimQ = rx(-p.aimPitch);
        aimQ = aimQ * rx(-p.recoil * (longGun ? 0.05f : 0.20f));
        if (longGun) {
            vec3 stock = shoulder[1] + vec3(0.045f, 0.035f, 0.02f);
            Xf aimed{stock + aimQ * vec3(0.f, 0.0f, 0.27f - 0.035f * p.recoil), aimQ};
            // low ready, muzzle down across the body; swings with the shoulders
            quat rq = qCh * ry(0.95f) * rx(0.55f) * rz(-0.25f);
            Xf ready{chestP + qCh * vec3(-0.10f, -0.05f + 0.01f * std::sin(ph * 2) * m, 0.27f), rq};
            gun = {mixv(ready.p, aimed.p, aim), glm::slerp(ready.q, aimed.q, aim)};
            gun.q = gun.q * rz(0.35f * rl) * rx(-0.15f * rl);
            blend(1, gun.p + gun.q * vec3(0, -0.012f, -0.088f), gun.q * handRot(-1, vec3(0.02f, -0.30f, 1), vec3(1, 0, 0)), vec3(-0.75f, -0.8f, -0.35f), 1.f);
            vec3 fore = p.weapon == W_SMG ? vec3(0, -0.035f, 0.20f) : vec3(0, -0.03f, 0.30f);
            vec3 fd = glm::normalize(vec3(-0.75f, 0.25f, 0.55f)), pn = vec3(-0.2f, 1, 0);
            vec3 lw = gun.p + gun.q * (fore - fd * 0.085f - vec3(0, 0.03f, 0));
            blend(0, lw, gun.q * handRot(1, fd, pn), vec3(0.35f, -1, 0.05f), 1.f);
            curl[0] = 0.95f; curl[1] = 1.35f;
        } else {
            Xf aimed{headP + vec3(-0.015f, 0.015f, 0) + aimQ * vec3(0, -0.02f, 0.50f - 0.05f * p.recoil), aimQ};
            Xf low; // hangs from the right hand
            low.q = handQ[1] * rx(PI * 0.5f);
            low.p = wrist[1] + handQ[1] * vec3(0, -0.088f, 0.012f);
            aimed.q = aimed.q * rz(0.3f * rl); aimed.p.y -= 0.06f * rl;
            float k = std::max(aim, rl * 0.8f);
            gun = {mixv(low.p, aimed.p, k), glm::slerp(low.q, aimed.q, k)};
            blend(1, gun.p + gun.q * vec3(0, -0.012f, -0.088f), gun.q * handRot(-1, vec3(0.05f, -0.18f, 1), vec3(1, 0, 0)), vec3(-0.6f, -1, -0.2f), k);
            blend(0, gun.p + gun.q * vec3(0.048f, -0.05f, -0.078f), gun.q * handRot(1, vec3(-0.45f, -0.15f, 1), vec3(-1, 0.1f, -0.35f)), vec3(0.6f, -1, -0.2f), k);
            curl[1] = 1.35f; curl[0] = lerpf(curl[0], 1.2f, k);
        }
        if (rl > 0) { // left hand: down to the belt for a magazine and back up
            float trip = std::sin(saturate((p.reload - 0.15f) / 0.6f) * PI);
            vec3 belt = B[B_PELVIS].p + qPel * vec3(0.17f, 0.10f, 0.10f);
            vec3 mag = gun.p + gun.q * vec3(0.0f, -0.17f, p.weapon == W_PISTOL ? -0.05f : 0.06f);
            blend(0, mixv(mag, belt, trip), glm::slerp(gun.q * handRot(1, vec3(-0.3f, 1, 0.2f), vec3(-1, 0, 0)), qPel * handRot(1, vec3(0, -1, 0.1f), vec3(-1, 0, 0)), trip), vec3(0.6f, -0.7f, -0.6f), rl);
        }
    } else {
        gun.q = handQ[1] * rx(PI * 0.5f);
        gun.p = wrist[1] + handQ[1] * vec3(0, -0.085f, 0.0f);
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
}

vec3 humanMuzzle(const mat4& root, const Skeleton& sk, const HumanPose& p) {
    BonePose bp; solveHuman(sk, p, bp);
    return vec3(root * vec4(bp.gun.p + bp.gun.q * vec3(0, 0.05f, muzzleLength(p.weapon)), 1.f));
}
