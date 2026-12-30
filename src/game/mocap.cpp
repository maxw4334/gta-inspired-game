#include "game/mocap.h"
#include "core/common.h"
#include <cstring>

namespace mocap {
namespace {
constexpr float FPS = 30.f;
constexpr int DIM = 28, REC = 140, AHEAD[3] = {6, 12, 20}; // frames: 0.2, 0.4 and 0.67 s
struct Take { uint32_t style, loop, first, count; };
struct Lib {
    std::string raw; const uint8_t* rec = nullptr; std::vector<Take> takes; std::vector<uint8_t> style; std::vector<uint16_t> of;
    std::vector<float> feat; float mean[DIM]{}, scale[DIM]{}; int n = 0;
    std::vector<int> pick[STYLES]; // frames a search may land on
} lib;
// Even strides from a stroll to a sprint, each the average of many (tools/mocap/gaits.py). In between, two are mixed.
constexpr int BEAT = 32;
struct Gait { float v, T; Sample f[BEAT]; };
std::vector<Gait> gaits;

inline int16_t i16(const uint8_t* p) { int16_t v; std::memcpy(&v, p, 2); return v; }
inline quat unpack(const uint8_t* p) {
    uint16_t u[3]; std::memcpy(u, p, 6);
    const int big = (u[0] >> 15) | (u[1] >> 15) << 1; float c[4], sum = 0; int j = 0;
    for (int i = 0; i < 4; i++) if (i != big) { c[i] = ((u[j++] & 0x7fff) / 32766.f * 2.f - 1.f) * 0.70711f; sum += c[i] * c[i]; }
    c[big] = std::sqrt(std::max(0.f, 1.f - sum));
    return quat(c[0], c[1], c[2], c[3]);
}
void read(int f, Sample& s) {
    const uint8_t* p = lib.rec + (size_t)f * REC;
    for (int i = 0; i < MOCAP_JOINTS; i++) s.q[i] = unpack(p + i * 6);
    p += MOCAP_JOINTS * 6;
    s.hip = vec3(i16(p), i16(p + 2), i16(p + 4)) * 0.001f; s.go = vec2(i16(p + 6), i16(p + 8)) * (0.0001f * FPS); s.turn = i16(p + 10) * (0.0001f * FPS); s.down = p[12];
}
// The frame `ahead` of f in the same take; false when the take has ended (then its last one).
bool later(int f, int ahead, int& g) {
    const Take& t = lib.takes[lib.of[f]]; int i = f - (int)t.first + ahead;
    if (t.loop) { g = t.first + i % t.count; return true; }
    g = t.first + std::min<int>(i, t.count - 1); return i < (int)t.count;
}
void readAt(float at, int take, Sample& s) {
    const int f = (int)at; int g; later(f, 1, g); const float k = at - f; Sample b; read(f, s); read(g, b); (void)take;
    for (int i = 0; i < MOCAP_JOINTS; i++) { quat q = glm::dot(s.q[i], b.q[i]) < 0 ? -b.q[i] : b.q[i]; s.q[i] = glm::normalize(s.q[i] * (1 - k) + q * k); }
    s.hip = glm::mix(s.hip, b.hip, k); s.go = glm::mix(s.go, b.go, k); s.turn = lerpf(s.turn, b.turn, k); if (k > 0.5f) s.down = b.down;
}
void feet(const Sample& s, vec3 out[2]) { // ankles, in the body's frame
    const Skeleton& sk = skeleton(false);
    for (int i = 0; i < 2; i++) {
        const int j = i ? J_THIGH_R : J_THIGH_L; const quat th = s.q[J_PELVIS] * s.q[j];
        out[i] = s.hip + s.q[J_PELVIS] * vec3(i ? -sk.hipX : sk.hipX, 0, 0) + th * vec3(0, -sk.thigh, 0) + th * s.q[j + 1] * vec3(0, -sk.shin, 0);
    }
}
vec3 toVec(quat q) { if (q.w < 0) q = -q; vec3 v(q.x, q.y, q.z); float l = glm::length(v); return l < 1e-6f ? v * 2.f : v * (2.f * std::atan2(l, q.w) / l); }
quat toQuat(vec3 v) { float l = glm::length(v); return l < 1e-6f ? quat(1, v.x * 0.5f, v.y * 0.5f, v.z * 0.5f) : glm::angleAxis(l, v / l); }

// features: path 3 x (x, z), facing 3 x (sin, cos), feet 2 x 3, their speed 2 x 3, hips' speed 3, how soon the take runs out 1
const float WEIGHT[DIM] = {1.0f, 1.0f, 1.1f, 1.1f, 1.2f, 1.2f, 0.7f, 0.7f, 0.8f, 0.8f, 0.9f, 0.9f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f, 0.55f, 0.55f, 0.55f, 0.55f, 0.55f, 0.55f, 0.6f, 0.4f, 0.9f, 0.f};
const int GROUP[DIM] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5};

void pathOf(int f, float* out) {
    vec2 p(0); float yaw = 0; int g = f, at = 0; Sample s; vec2 go(0); float turn = 0; bool more = true;
    for (int i = 1; i <= AHEAD[2]; i++) {
        if (more) { more = later(f, i, g); const uint8_t* r = lib.rec + (size_t)g * REC + MOCAP_JOINTS * 6 + 6; go = vec2(i16(r), i16(r + 2)) * 0.0001f; turn = i16(r + 4) * 0.0001f; }
        else turn *= 0.85f; // past the end it goes on as it was
        yaw += turn; const float c = std::cos(yaw), sn = std::sin(yaw);
        p += vec2(go.x * c + go.y * sn, go.y * c - go.x * sn);
        if (i == AHEAD[at]) { out[at * 2] = p.x; out[at * 2 + 1] = p.y; out[6 + at * 2] = sn; out[7 + at * 2] = c; at++; }
    }
}
}

static void loadGaits() {
    std::string raw; uint32_t head[3];
    if (!loadGameFile("data/anim/gaits.bin", raw) || raw.size() < 16 || std::memcmp(raw.data(), "GAI1", 4)) { LOGE("mocap: no even strides"); return; }
    std::memcpy(head, raw.data() + 4, 12); constexpr size_t FR = (MOCAP_JOINTS * 4 + 4) * 4;
    if (head[0] < 2 || head[0] > 16 || head[1] != BEAT || head[2] != MOCAP_JOINTS || raw.size() != 16 + head[0] * (8 + BEAT * FR)) { LOGE("mocap: strides are the wrong size"); return; }
    const char* p = raw.data() + 16; gaits.resize(head[0]);
    for (auto& g : gaits) {
        std::memcpy(&g.v, p, 4); std::memcpy(&g.T, p + 4, 4); p += 8;
        for (auto& s : g.f) {
            float x[MOCAP_JOINTS * 4 + 4]; std::memcpy(x, p, FR); p += FR;
            for (int i = 0; i < MOCAP_JOINTS; i++) s.q[i] = glm::normalize(quat(x[i * 4], x[i * 4 + 1], x[i * 4 + 2], x[i * 4 + 3]));
            const float* e = x + MOCAP_JOINTS * 4; s.hip = vec3(e[0], e[1], e[2]); s.down = (uint8_t)e[3]; s.go = vec2(0, g.v);
        }
    }
}
static quat near4(quat a, quat b, float k) { if (glm::dot(a, b) < 0) b = -b; return glm::normalize(a * (1 - k) + b * k); }
static float strideAt(float v, Sample* s, float at) { // seconds a stride takes at that speed, and the body that far into it
    int i = 0; while (i + 2 < (int)gaits.size() && v > gaits[i + 1].v) i++;
    const Gait &a = gaits[i], &b = gaits[i + 1]; float k = saturate((v - a.v) / (b.v - a.v));
    if (a.v < 2.f && b.v > 2.5f) k = smoothstepf(0.42f, 0.62f, k); // a walk or a run: half of each is a lunge
    if (s) {
        const float f = (at - std::floor(at)) * BEAT; const int m = std::min((int)f, BEAT - 1), n = (m + 1) % BEAT; const float r = f - m;
        for (int j = 0; j < MOCAP_JOINTS; j++) s->q[j] = near4(near4(a.f[m].q[j], a.f[n].q[j], r), near4(b.f[m].q[j], b.f[n].q[j], r), k);
        s->hip = glm::mix(glm::mix(a.f[m].hip, a.f[n].hip, r), glm::mix(b.f[m].hip, b.f[n].hip, r), k);
        s->down = (k < 0.5f ? a : b).f[r < 0.5f ? m : n].down; s->go = vec2(0, v); s->turn = 0;
    }
    return lerpf(a.v * a.T, b.v * b.T, k) / std::max(clampf(v, a.v * 0.8f, b.v * 1.15f), 0.3f);
}

bool loaded() { return lib.n > 0; }
int frames() { return lib.n; }

bool load() {
    if (loaded()) return true;
    if (!loadGameFile("data/anim/moves.bin", lib.raw)) { LOGE("mocap: no clips, moving without them"); return false; }
    uint32_t head[3]; const size_t size = lib.raw.size();
    if (size < 16 || std::memcmp(lib.raw.data(), "MOV2", 4)) { LOGE("mocap: not a clip file"); return false; }
    std::memcpy(head, lib.raw.data() + 4, 12);
    if (head[2] != MOCAP_JOINTS || size != 16 + (size_t)head[0] * 16 + (size_t)head[1] * REC) { LOGE("mocap: clip file is the wrong size"); return false; }
    lib.takes.resize(head[0]); std::memcpy(lib.takes.data(), lib.raw.data() + 16, head[0] * 16);
    lib.rec = (const uint8_t*)lib.raw.data() + 16 + head[0] * 16;
    const int n = head[1]; lib.of.assign(n, 0); lib.feat.assign((size_t)n * DIM, 0.f);
    for (size_t t = 0; t < lib.takes.size(); t++) {
        const Take& k = lib.takes[t]; if (k.style >= STYLES || !k.count || k.first + k.count > (uint32_t)n) { LOGE("mocap: take %d is broken", (int)t); return false; }
        for (uint32_t i = 0; i < k.count; i++) lib.of[k.first + i] = (uint16_t)t;
    }
    std::vector<vec3> foot((size_t)n * 2); std::vector<vec3> hip(n);
    for (int f = 0; f < n; f++) { Sample s; read(f, s); vec3 a[2]; feet(s, a); foot[f * 2] = a[0]; foot[f * 2 + 1] = a[1]; hip[f] = s.hip + vec3(0); }
    for (int f = 0; f < n; f++) {
        float* x = &lib.feat[(size_t)f * DIM]; int g; pathOf(f, x);
        const Take& t = lib.takes[lib.of[f]]; int from = f; bool more = later(f, 1, g); if (!more || g == f) { g = f; from = std::max<int>(t.first, f - 1); }
        for (int i = 0; i < 2; i++) { const vec3 a = foot[f * 2 + i], u = (foot[g * 2 + i] - foot[from * 2 + i]) * FPS; for (int c = 0; c < 3; c++) { x[12 + i * 3 + c] = a[c]; x[18 + i * 3 + c] = u[c]; } }
        const uint8_t* r = lib.rec + (size_t)f * REC + MOCAP_JOINTS * 6;
        x[24] = i16(r + 6) * 0.0001f * FPS; x[25] = (hip[g].y - hip[from].y) * FPS; x[26] = i16(r + 8) * 0.0001f * FPS;
        bool low = false; // a crouched turn off a sports field answers no flick of the stick
        if (t.style == Street) {
            const float v = std::hypot(x[24], x[26]), least = v < 0.3f ? 0.875f : v < 2.f ? 0.860f : 0.800f;
            for (int i = 0, k; i <= 12 && !low; i += 3) { later(f, i, k); low = hip[k].y < least; }
        }
        const bool near_ = low || !t.loop && f - (int)t.first + 5 > (int)t.count; // nothing left to play
        if (!near_) lib.pick[t.style].push_back(f);
    }
    // each group of numbers on the scale of its own spread, so that metres, radians and metres a second can be added up
    float var[6]{}; int count[6]{};
    for (int c = 0; c < DIM; c++) { double m = 0, q = 0; for (int f = 0; f < n; f++) m += lib.feat[(size_t)f * DIM + c]; m /= n; for (int f = 0; f < n; f++) { double d = lib.feat[(size_t)f * DIM + c] - m; q += d * d; } lib.mean[c] = (float)m; var[GROUP[c]] += (float)(q / n); count[GROUP[c]]++; }
    for (int c = 0; c < DIM; c++) lib.scale[c] = WEIGHT[c] / std::max(0.02f, std::sqrt(var[GROUP[c]] / count[GROUP[c]]));
    for (int f = 0; f < n; f++) for (int c = 0; c < DIM; c++) { float& x = lib.feat[(size_t)f * DIM + c]; x = (x - lib.mean[c]) * lib.scale[c]; }
    for (int f = 0; f < n; f++) { const Take& t = lib.takes[lib.of[f]]; const float left = float(t.first + t.count - f); lib.feat[(size_t)f * DIM + 27] = t.loop ? 0.f : 0.8f * std::sqrt(std::max(0.f, 1.f - left / 35.f)); } // about to run out
    lib.n = n; loadGaits();
    LOGI("mocap: %d frames in %d takes, %.1f minutes", n, (int)lib.takes.size(), n / FPS / 60.f);
    return true;
}

static float costOf(int f, const float* q, float best, float feet) {
    const float* x = &lib.feat[(size_t)f * DIM]; float s = 0;
    for (int i = 0; i < 12; i++) { const float d = x[i] - q[i]; s += d * d; }
    if (s >= best) return s;
    float a = 0;
    for (int i = 12; i < 24; i++) { const float d = x[i] - q[i]; a += d * d; }
    for (int i = 24; i < DIM; i++) { const float d = x[i] - q[i]; s += d * d; }
    return s + a * feet;
}

void Mover::carryOver(const Sample& s, const Sample& n, float step) {
    if (!history) return;
    const float dt = std::max(lastDt, 1e-3f);
    for (int i = 0; i < MOCAP_JOINTS; i++) { // where it is now, and how fast it moves, against where the new clip has it
        const quat now = last.q[i], inv = glm::conjugate(s.q[i]);
        x[i] = toVec(inv * now);
        const vec3 mine = toVec(glm::conjugate(before.q[i]) * now) / dt, its = toVec(inv * n.q[i]) / step;
        v[i] = glm::clamp(mine - its, vec3(-14.f), vec3(14.f));
    }
    hx = last.hip - s.hip; hv = glm::clamp((last.hip - before.hip) / dt - (n.hip - s.hip) / step, vec3(-2.f), vec3(2.f));
}

void Mover::jump(int to, HumanPose& pose) {
    Sample s, n; int g; (void)pose; read(to, s); later(to, 1, g); read(g, n); carryOver(s, n, 1.f / FPS);
    at = (float)to; takeNow = lib.of[to]; since = 0; jumps++;
}

// The pose of the clip, plus what is left of the one before; and the clip's direction against the real one.
void Mover::show(const Sample& s, HumanPose& pose, float speed, float wantRate, float wantReach, float dt) {
    Captured& mo = pose.mo; Sample out = s;
    const float w = 13.f, e = std::exp(-w * dt); // critically damped: nine tenths gone in 0.3 s
    for (int i = 0; i < MOCAP_JOINTS; i++) {
        const vec3 j = v[i] + x[i] * w; x[i] = (x[i] + j * dt) * e; v[i] = (v[i] - j * w * dt) * e;
        out.q[i] = glm::normalize(s.q[i] * toQuat(x[i]));
    }
    { const vec3 j = hv + hx * w; hx = (hx + j * dt) * e; hv = (hv - j * w * dt) * e; out.hip = s.hip + hx; }
    before = history ? last : out; last = out; history = true; lastDt = dt;
    const float its = glm::length(s.go), ease = expDecay(9.f, dt);
    rate += (wantRate - rate) * ease; reach += (wantReach - reach) * ease;
    const float turnBy = its > 0.3f && speed > 0.3f ? clampf(wrapAngle(std::atan2(pose.move.x, pose.move.y) - std::atan2(s.go.x, s.go.y)), -0.9f, 0.9f) : 0.f;
    side += (turnBy - side) * ease;
    for (int i = 0; i < MOCAP_JOINTS; i++) mo.q[i] = out.q[i];
    mo.hip = out.hip;
    if (const uint8_t landed = s.down & ~mo.down & 3; landed && speed > 0.3f) { // the gait's clock runs with the feet: whatever is still timed by it keeps step
        mo.strikes++; pose.phase += wrapAngle((landed & 2 ? 0.f : PI) - pose.phase) * 0.7f;
    }
    mo.down = s.down; mo.reach = reach; mo.side = side;
}

void Mover::step(HumanPose& pose, vec2 want, float turnRate, Style style, float k, float dt, float hz) {
    Captured& mo = pose.mo;
    if (!loaded()) { mo.k = 0; return; }
    if (k <= 0 && mo.k <= 0) { live = false; history = false; return; }
    mo.k += clampf(k - mo.k, -dt * 5.f, dt * 5.f);
    if (dt <= 0) return;
    if (!live) { live = true; at = -1; history = false; wait = 0; for (int i = 0; i < MOCAP_JOINTS; i++) x[i] = v[i] = vec3(0); hx = hv = vec3(0); rate = reach = 1; side = 0; steady = false; }
    const float speed = glm::length(pose.move);
    if (style != Street && std::max(speed, glm::length(want)) > (style == LimpL || style == LimpR ? 2.4f : style == Rushed ? 3.2f : 1.9f)) style = Street;
    if (style != was) { was = style; wait = 0; }
    if (glm::length(want) > 0.5f && speed < 0.3f) wait = std::min(wait, 0.03f); // off at once
    // ---- going along: one even stride, slower or quicker, no searching about. Setting off, pulling up and turning sharply stay with the clips.
    if (!gaits.empty()) {
        const float far_ = glm::length(want), off = speed > 0.3f ? std::fabs(std::atan2(pose.move.x, pose.move.y)) : 3.f, aim_ = far_ > 0.3f ? std::fabs(std::atan2(want.x, want.y)) : 3.f, spin = std::fabs(turnRate);
        const bool keep = style == Street && (steady ? speed > 0.8f && far_ > 0.6f && far_ > speed * 0.45f && off < 0.75f && aim_ < 1.1f && spin < 3.2f
                                                     : speed > 1.0f && far_ > 0.9f && far_ > speed * 0.6f && off < 0.45f && aim_ < 0.6f && spin < 1.8f && history && since > 0.12f);
        if (keep && !steady) { // in on the foot he is on
            vec3 a[2], b[2], c[2]; feet(last, a); feet(before, b); float best = 1e9f; goes = speed; const float T = strideAt(goes, nullptr, 0), dt0 = std::max(lastDt, 1e-3f);
            for (int i = 0; i < BEAT; i++) {
                Sample s, n; strideAt(goes, &s, i / (float)BEAT); strideAt(goes, &n, (i + 1) / (float)BEAT); vec3 d[2]; feet(s, c); feet(n, d); float cost_ = 0;
                for (int k2 = 0; k2 < 2; k2++) { const vec3 p = c[k2] - a[k2], u = ((d[k2] - c[k2]) * (BEAT / T) - (a[k2] - b[k2]) / dt0) * 0.12f; cost_ += glm::dot(p, p) + glm::dot(u, u); }
                if (cost_ < best) { best = cost_; stride = i / (float)BEAT; }
            }
            Sample s, n; strideAt(goes, &s, stride); strideAt(goes, &n, stride + 1.f / BEAT); carryOver(s, n, T / BEAT); jumps++;
        }
        if (!keep && steady) { at = -1; wait = 0; since = 0; }
        steady = keep;
        if (steady) {
            goes += (speed - goes) * expDecay(8.f, dt); since += dt;
            const float T = strideAt(goes, nullptr, 0); stride += dt / T; stride -= std::floor(stride);
            Sample s; strideAt(goes, &s, stride); show(s, pose, speed, 1.f, clampf(speed / std::max(goes, 0.3f), 0.8f, 1.2f), dt); return;
        }
    }
    // ---- on in the clip, quicker or slower as the ground goes by
    bool ended = at < 0;
    if (!ended) {
        const Take& t = lib.takes[takeNow]; at += dt * FPS * rate;
        if (t.loop) { while (at >= t.first + t.count) at -= (float)t.count; }
        else if (at >= t.first + t.count - 1.02f) { at = t.first + t.count - 1.02f; ended = true; }
        if ((int)at < (int)t.first) at = (float)t.first;
    }
    wait -= dt; since += dt;
    if (ended || wait <= 0) {
        const bool still = speed < 0.12f && glm::length(want) < 0.1f && std::fabs(turnRate) < 0.3f;
        wait = still && since > 0.5f ? 0.4f : 1.f / std::max(hz, 1.f);
        // ---- what is wanted: the path of the next two thirds of a second, and the feet as they are
        float q[DIM]{}; vec2 p(0), go = pose.move; float yaw = 0, turn = clampf(turnRate, -5.f, 5.f); int a = 0;
        // the library walks and runs at people's paces; past those the nearest is quickened
        for (int i = 1; i <= AHEAD[2]; i++) {
            go += (want - go) * (1.f - std::exp(-4.5f / FPS)); yaw += turn / FPS; turn *= 0.90f;
            const float c = std::cos(yaw), sn = std::sin(yaw); p += vec2(go.x * c + go.y * sn, go.y * c - go.x * sn) / FPS;
            if (i == AHEAD[a]) { q[a * 2] = p.x; q[a * 2 + 1] = p.y; q[6 + a * 2] = sn; q[7 + a * 2] = c; a++; }
        }
        const int cur = at < 0 ? -1 : (int)at;
        q[24] = pose.move.x; q[26] = pose.move.y;
        for (int c = 0; c < DIM; c++) q[c] = (q[c] - lib.mean[c]) * lib.scale[c];
        q[27] = still ? -1.f : 0.f;
        if (cur >= 0) { const float* x0 = &lib.feat[(size_t)cur * DIM]; for (int c = 12; c < 24; c++) q[c] = x0[c]; q[25] = x0[25]; }
        else if (history) { // out of the even stride: from the feet as they are
            vec3 a2[2], b2[2]; feet(last, a2); feet(before, b2); const float d2 = std::max(lastDt, 1e-3f);
            for (int i = 0; i < 2; i++) for (int c = 0; c < 3; c++) { const int f0 = 12 + i * 3 + c, f1 = f0 + 6; q[f0] = (a2[i][c] - lib.mean[f0]) * lib.scale[f0]; q[f1] = ((a2[i][c] - b2[i][c]) / d2 - lib.mean[f1]) * lib.scale[f1]; }
        } else for (int c = 12; c < 24; c++) q[c] = 0;
        const float feetK = still ? 0.12f : glm::length(want) < 0.1f ? lerpf(0.15f, 0.7f, saturate(speed / 3.f)) : 1.f; // at rest: over to standing, wherever the feet were left
        float best = 1e9f; int to = -1;
        if (cur >= 0 && !ended && lib.takes[takeNow].style == style) { Sample s; read(cur, s); best = costOf(cur, q, 1e9f, feetK) * 0.82f - (still && s.down == 3 && glm::length(s.go) < 0.12f ? 1.2f : still ? 0.f : 0.12f); } // staying put is worth something
        const float stay = best;
        for (int f : lib.pick[style]) {
            if (cur >= 0 && f > cur - 25 && f <= cur + 3 && lib.of[f] == takeNow && !lib.takes[takeNow].loop) continue; // not the same moment over again
            const float c = costOf(f, q, best, feetK); if (c < best) { best = c; to = f; }
        }
        cost = best;
        if (to >= 0 && (cur < 0 || ended || since > 0.12f || best < stay * 0.5f)) {
            const bool sameSpot = cur >= 0 && lib.of[to] == takeNow && std::abs(to - cur) < 5 && !ended;
            if (!sameSpot) jump(to, pose);
        }
        if (at < 0) return;
    }
    // ---- the clip's pace against the real one: partly quicker feet, the rest longer steps
    Sample s; readAt(at, takeNow, s);
    const float its = glm::length(s.go), ratio = its > 0.25f && speed > 0.15f ? clampf(speed / its, 0.4f, 2.6f) : 1.f, r = clampf(std::pow(ratio, 0.45f), 0.72f, 1.24f);
    show(s, pose, speed, speed < 0.15f && its > 0.3f ? 1.3f : r, speed < 0.15f ? (its > 0.3f ? 0.3f : 1.f) : clampf(ratio / r, 0.45f, 2.0f), dt);
}
}
