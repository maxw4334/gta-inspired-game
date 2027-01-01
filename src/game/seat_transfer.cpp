// Getting in and out of cars: walk round to the door, take the handle, fold into the seat, pull the door shut.
#include "game/human.h"
#include "game/vehicle.h"
#include "game/pace.h"

namespace {
constexpr float REACH = 0.32f, SIT = 0.56f, PULL = 0.24f;      // getting in: hand to handle, into the seat, door shut
constexpr float PUSH = 0.32f, STAND = 0.82f, AWAY = 0.44f;     // getting out: door open, up and out, a hand to shut it
float part(float t, float a, float b) { return street_motion::fold((t - a) / std::max(b - a, 1e-3f)); }
}

SeatTransfer SeatTransfer::make(const Vehicle& car, int place, vec3 from, float facing, bool in, float quick, float wait) {
    SeatTransfer s;
    const auto& def = car.def;
    const auto& door = def.nearSource->door[place & 1];
    mat4 m = car.bodyMatrix(1.f);
    float sx = place & 1 ? -1.f : 1.f, hw = def.size.x * 0.5f, back = place >= 2 ? 1.35f : 0.f;
    s.side = place & 1; s.place = place; s.entering = in; s.quick = quick; s.wait = wait;
    s.seat = vec3(m * vec4(def.seat * vec3(sx, 1, 1) - vec3(0, 0, back), 1));
    s.yaw = std::atan2(car.forward().x, car.forward().z); s.startYaw = facing; s.drop = def.seatDrop; s.fit = def.style == "sports" ? 0.93f : 0.97f;
    s.threshold = car.position() + car.rotation() * vec3(sx * (hw + 0.50f), 0, std::max(door.z1 + 0.03f, def.seat.z - 0.42f) - back);
    s.threshold.y = from.y;
    s.path[0] = from; s.points = 1;
    if (in) { // round the nearer end if they are on the other side
        vec3 l = glm::inverse(car.rotation()) * (from - car.position());
        float hl = def.size.z * 0.5f + 0.45f, out = hw + 0.5f;
        auto add = [&](float x, float z) { vec3 p = car.position() + car.rotation() * vec3(x, 0, z); p.y = from.y; s.path[s.points++] = p; };
        if (l.x * sx < hw * 0.9f) {
            float end = l.z > 0 ? hl : -hl;
            if (std::fabs(l.z) < hl && l.x * sx < 0) add(-sx * out, end);
            add(sx * out, end);
        }
        // His own door stands open and he comes from the front: round the tip of it, not through it.
        const float len = std::fabs(door.hinge.z - door.z1), tip = hw + len * 0.95f + 0.38f; const vec3 at = glm::inverse(car.rotation()) * (s.path[s.points - 1] - car.position());
        if (place < 2 && car.doorOpen(place) > 0.3f && at.z > door.hinge.z - len * 0.55f && s.points < 4) { add(sx * tip, door.hinge.z + 0.05f); }
        s.path[s.points++] = s.threshold;
        for (int i = 1; i < s.points; i++) s.walk += glm::length(s.path[i] - s.path[i - 1]);
        s.walk = s.walk < 0.25f ? 0.f : std::max(0.16f, s.walk / pace::TO_DOOR);
        s.duration = s.walk + (REACH + wait + SIT + PULL) * quick;
    } else s.duration = (PUSH + STAND + AWAY) * quick;
    s.remaining = s.duration;
    return s;
}

bool SeatTransfer::doorWanted() const {
    float t = (duration - remaining) - walk;
    if (entering) return t > 0.10f * quick - 0.02f && t < (REACH + wait + SIT * 0.94f) * quick;
    return t >= hold && t < hold + (PUSH + STAND + 0.16f) * quick;
}

void SeatTransfer::solve(BonePose& out, mat4& root, HumanPose& up, bool female) const {
    float t = duration - remaining, in, reachK, facing; // in: 0 on their feet, 1 in the seat
    vec3 feet = threshold; int hand;
    float sx = side ? -1.f : 1.f, toCar = yaw - sx * PI * 0.5f;
    up = {}; up.time = t; up.seed = 3;
    if (entering) {
        float w = walk > 0 ? saturate(t / walk) : 1.f, a = (t - walk) / quick;
        if (w < 1) {
            float total = 0, left; for (int i = 1; i < points; i++) total += glm::length(path[i] - path[i - 1]);
            left = total * (w + 0.12f * std::sin(w * PI) * (1 - w)); // brakes a little as they get there
            int i = 1; while (i + 1 < points && left > glm::length(path[i] - path[i - 1])) { left -= glm::length(path[i] - path[i - 1]); i++; }
            float l = std::max(glm::length(path[i] - path[i - 1]), 0.01f);
            feet = glm::mix(path[i - 1], path[i], saturate(left / l));
            vec3 d = path[i] - path[i - 1]; float go = std::atan2(d.x, d.z);
            if (i > 1) { vec3 e = path[i - 1] - path[i - 2]; float was = std::atan2(e.x, e.z); go = was + wrapAngle(go - was) * saturate(left / 0.7f); }
            facing = startYaw + wrapAngle(go - startYaw) * saturate(t / 0.18f);
            float near_ = smoothstepf(0.72f, 1.f, w); facing += wrapAngle(toCar - facing) * near_;
            up.speed = total / walk * (1.f - 0.7f * near_); up.move = vec2(0, up.speed);
            up.phase = 2 * PI * total * w / strideLength(std::max(1.f, up.speed));
        } else facing = toCar;
        float s0 = REACH + wait;
        in = saturate((a - s0) / SIT);
        facing += wrapAngle(yaw - facing) * street_motion::fold((in - 0.12f) / 0.75f);
        hand = side ? 0 : 1; // the hand nearer the rear edge of the door
        reachK = in < 1 ? part(a, -0.16f, 0.10f) * (1 - part(a, s0 + 0.02f, s0 + 0.22f)) : 0.f;
        if (in > 0.55f) { hand = side ? 1 : 0; reachK = part(in, 0.60f, 0.92f) * (1 - part(a, s0 + SIT + PULL * 0.6f, s0 + SIT + PULL)); }
    } else {
        float a = (t - hold) / quick;
        in = 1.f - saturate((a - PUSH) / STAND);
        facing = yaw + sx * 0.95f * std::sin(saturate(1.f - in) * PI) * 0.8f;
        hand = side ? 1 : 0;
        reachK = t < hold ? 0.f : part(a, -0.05f, 0.14f) * (1 - part(a, PUSH + 0.10f, PUSH + 0.34f));
        if (a > PUSH + STAND * 0.7f) { // turns back to the door and pushes it to
            const float s0 = PUSH + STAND;
            hand = side ? 0 : 1; reachK = part(a, s0 - 0.18f, s0 + 0.08f) * (1 - part(a, s0 + 0.24f, s0 + AWAY));
            facing += wrapAngle(yaw - sx * 0.35f - facing) * reachK;
        }
    }
    const float heave = pulled == 1 && !entering ? std::sin(saturate(1.f - in) * PI) : 0.f; // hauled out: shoulders first, arms anywhere
    if (heave > 0) { facing = yaw + sx * lerpf(0.15f, 1.10f, street_motion::fold(1.f - in)); up.shove = vec2(sx * 0.9f, -0.3f) * heave; up.hit = heave * 0.6f; }
    if (pulled == 2 && !entering && t > hold * 0.6f) up.handsUp = part(t, hold * 0.6f, hold + PUSH * 0.5f);
    if (grabK > 0) feet += glm::angleAxis(yaw, vec3(0, 1, 0)) * vec3(sx * tug, 0, 0);
    // the hips go down first, then across the sill; the head ducks under the roof
    float pose = street_motion::fold(in * 1.22f), across = street_motion::fold((in - 0.14f) / 0.80f), bend = std::sin(saturate(in * 1.05f) * PI);
    up.crouch = bend * 0.42f;
    const float leap = dive && !entering ? street_motion::fold((1.f - in) / 0.50f) : 0.f; // shoulders first, forward and away from the car
    if (leap > 0) { up.dive = leap * 0.85f; up.crouch *= 1 - leap; facing = lerpf(facing, yaw + sx * 0.85f, leap); }
    HumanPose sit{}; sit.seat = 1; sit.seatDrop = drop; sit.time = t; sit.driving = entering && place == 0 && in > 0.9f && reachK <= 0;
    vec3 seat = this->seat; // or on the way across from the other one
    if (slide > 0) { float k = street_motion::fold(entering ? 1.f - remaining / slide : 1.f - t / slide); seat += slideBy * k + vec3(0, 0.05f * std::sin(k * PI), 0); }
    vec3 origin = glm::mix(feet, seat, across);
    origin.y = lerpf(feet.y, seat.y, street_motion::fold(in * 1.15f)) + bend * 0.02f;
    origin.y += leap * 0.30f;
    root = glm::rotate(glm::translate(mat4(1.f), origin), facing, vec3(0, 1, 0));
    root = glm::scale(root, vec3(lerpf(1.f, fit, across))); // as they are drawn once they sit there, or the head goes through a low roof
    if (leap > 0) root = glm::rotate(root, leap * 1.05f, vec3(1, 0, 0));
    if (heave > 0) { const float lean = 0.62f * heave, rel = wrapAngle(yaw + sx * PI * 0.5f - facing); root = glm::rotate(root, lean, vec3(std::cos(rel), 0, -std::sin(rel))); } // tipped out of the car, toward whoever has them
    if (pulled == 2 && !entering) sit.handsUp = up.handsUp;
    if (grabK > 0) for (int i = 0; i < 2; i++) { up.reach[i] = sit.reach[i] = vec3(glm::inverse(root) * vec4(grab[i], 1)); up.reachK[i] = sit.reachK[i] = grabK; }
    if (reachK > 0 && hasHandle && grabK < 0.5f) {
        vec3 l = vec3(glm::inverse(root) * vec4(handle, 1));
        up.reach[hand] = sit.reach[hand] = l; up.reachK[hand] = sit.reachK[hand] = reachK;
    }
    BonePose b; const auto& sk = skeleton(female);
    solveHuman(sk, sit, out); solveHuman(sk, up, b);
    const float under = fit < 0.95f ? part(in, 0.30f, 0.60f) * (1 - part(in, 0.93f, 1.f)) : 0.f; // still or already under the roof of a low car: bend right down
    quat duck = glm::angleAxis(bend * 0.70f + under * 0.50f + grabK * std::max(0.f, 0.42f - tug), vec3(1, 0, 0));
    for (int i = 0; i < BONE_COUNT; ++i) {
        out.b[i].p = glm::mix(b.b[i].p, out.b[i].p, pose);
        quat q = b.b[i].q; if (glm::dot(q, out.b[i].q) < 0) q = -q;
        out.b[i].q = glm::slerp(q, out.b[i].q, pose);
    }
    // everything above the hips leans forward under the door frame
    vec3 hip = out.b[B_PELVIS].p;
    for (int i = 0; i < BONE_COUNT; ++i)
        if (i != B_PELVIS && !(i >= B_THIGH_L && i <= B_TOE_L) && !(i >= B_THIGH_R && i <= B_TOE_R)) {
            float k = (1.f - reachK * 0.6f) * (1 - leap); quat d = glm::slerp(quat(1, 0, 0, 0), duck, k);
            out.b[i].p = hip + d * (out.b[i].p - hip); out.b[i].q = d * out.b[i].q;
        }
}

vec3 SeatTransfer::eyes(bool female) const {
    BonePose b; mat4 root; HumanPose up; solve(b, root, up, female);
    return vec3(root * vec4(b.b[B_HEAD].p + b.b[B_HEAD].q * vec3(0, 0.09f, 0.10f), 1));
}

void SeatTransfer::draw(Renderer& r, const Outfit& outfit, dvec3 cam, float scale, bool noHead, BonePose* kept) const {
    BonePose b; mat4 root; HumanPose up; solve(b, root, up, outfit.female); if (kept) *kept = b;
    up.noHead = noHead; if (noHead) up.seed = 8;
    drawHumanPosed(r, glm::scale(root, vec3(scale)), b, up, outfit, cam);
}
