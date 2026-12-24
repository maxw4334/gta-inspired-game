#include "audio/engine_sound.h"

namespace {
struct Spec {
    int cyl; float redline;
    int bank[8];            // which of the two pipes each firing goes down, in firing order
    float uneven[8];        // how hard each cylinder hits
    float pipeMs[2];        // how long a pulse takes to the tailpipe and back
    float ring;             // how much of it comes back
    float muffLo, muffHi;   // silencer: closed at idle, open flat out (Hz)
    float bodyHz, barkHz;   // the boom of the car and the bark of the exhaust
    float body, bark, intake, clatter, pops, vol;
};
const Spec SPECS[(int)EngineKind::COUNT] = {
    // four: buzzy, fairly even
    {4, 6500, {0, 0, 0, 0}, {1.f, .84f, 1.12f, .92f}, {9.5f, 9.5f}, .52f, 900, 4200, 118, 520, .30f, .95f, .60f, .10f, 0.f, 1.05f},
    // six: smoother and lower
    {6, 6000, {0, 1, 0, 1, 0, 1}, {1.f, .88f, 1.08f, .93f, 1.05f, .87f}, {11.f, 11.8f}, .50f, 800, 3600, 104, 430, .36f, .85f, .55f, .08f, 0.f, 1.05f},
    // V8: the two banks fire unevenly, which is the burble
    {8, 6000, {0, 1, 1, 0, 1, 0, 0, 1}, {1.f, .72f, 1.18f, .85f, 1.1f, .7f, 1.12f, .88f}, {12.5f, 14.3f}, .62f, 850, 4400, 88, 330, .50f, 1.15f, .50f, .07f, .6f, 1.0f},
    // sports: high, hard and open
    {8, 8000, {0, 1, 0, 1, 0, 1, 0, 1}, {1.f, .92f, 1.07f, .95f, 1.05f, .9f, 1.08f, .96f}, {6.8f, 7.4f}, .58f, 1100, 7000, 150, 760, .28f, 1.15f, .80f, .06f, 1.f, .95f},
    // diesel: slow, heavy, with knock
    {6, 3600, {0, 0, 0, 0, 0, 0}, {1.f, .85f, 1.12f, .92f, 1.15f, .88f}, {15.f, 15.f}, .55f, 750, 2900, 76, 300, .55f, .80f, .65f, .80f, 0.f, 1.10f},
};
inline float svf(float x, float& lo, float& band, float f, float q) { lo += f * band; band += f * (x - lo - q * band); return band; }
} // namespace

void EngineSound::init(float s, uint32_t seed) { sr = s; rng = Rng(seed); }

void EngineSound::setKind(EngineKind k) {
    kind = (int)k; nextCyl = 0; phase = 0; rpm = 0; on = 0; load = 0; slip = 0; speed = 0;
}

void EngineSound::control(float r, float l, float v, float s, float w, bool off, float dop, float dt) {
    const Spec& sp = SPECS[kind];
    auto ease = [&](float& a, float b, float rate) { a += (b - a) * (1.f - std::exp(-dt * rate)); };
    ease(on, r > 50.f ? 1.f : 0.f, 7.f);
    if (r > 50.f) ease(rpm, r, rpm < 100.f ? 200.f : 28.f);
    ease(load, saturate(l), l > load ? 16.f : 9.f);
    ease(speed, v, 8.f); ease(slip, saturate(s), 14.f); ease(doppler, dop, 20.f); ease(wet, w, 3.f); ease(rough, off ? 1.f : 0.f, 8.f);
    float n = saturate(rpm / sp.redline);
    // a firing pushes gas for roughly a sixth of a turn
    decay = std::exp(-1.f / (sr * clampf(10.f / std::max(rpm, 400.f), 0.0009f, 0.009f)));
    float hz = lerpf(sp.muffLo, sp.muffHi, saturate(0.12f + load * 0.55f + n * n * 0.5f));
    cut = 1.f - std::exp(-2.f * PI * hz / sr);
    popRate = load < 0.08f && n > 0.42f ? sp.pops * 22.f * (n - 0.35f) / sr : 0.f;
}

float EngineSound::tick() {
    const Spec& sp = SPECS[kind];
    float out = 0;
    float n = saturate(rpm / sp.redline);
    if (on > 0.004f && rpm > 50.f) {
        phase += rpm / 120.f * doppler / sr;
        // each firing in turn, hitting a little differently every time
        while (phase * sp.cyl >= nextCyl + 1) {
            int c = nextCyl % sp.cyl;
            float a = sp.uneven[c] * (1.f + rng.n() * lerpf(0.20f, 0.13f, n)) * (0.26f + 0.74f * load) * (0.75f + 0.5f * n);
            env[sp.bank[c]] += a;
            if (++nextCyl >= sp.cyl) { nextCyl = 0; phase -= 1.f; }
        }
        if (popRate > 0 && rng.f() < popRate) pop = rng.range(0.5f, 1.3f);
        pop *= 0.9975f;
        float gas = 0, push = 0;
        for (int b = 0; b < 2; b++) {
            env[b] *= decay;
            envS[b] += (env[b] - envS[b]) * 0.28f;
            push += envS[b];
            float x = envS[b] * (1.f + rng.n() * (0.35f + 0.75f * load)) + (b == 0 ? pop * rng.n() * 0.9f : 0.f);
            Pipe& p = pipe[b];
            int len = std::min(PIPE - 1, (int)(sp.pipeMs[b] * 0.001f * sr));
            float back = p.d[(p.p + PIPE - len) % PIPE];
            p.lp += (back - p.lp) * 0.33f;
            float y = x - p.lp * sp.ring;         // the open end sends it back upside down
            p.d[p.p] = y; p.p = (p.p + 1) % PIPE;
            gas += y;
        }
        dc += (gas - dc) * 0.0025f;
        float g = gas - dc;
        svf(g, body1, body2, 2.f * std::sin(PI * sp.bodyHz / sr), 0.45f);
        svf(g, bark1, bark2, 2.f * std::sin(PI * sp.barkHz * (1.f + 0.5f * n) / sr), 0.55f);
        float mixd = g * 0.55f + body2 * sp.body + bark2 * sp.bark * (0.35f + 0.65f * load);
        mL1 += (mixd - mL1) * cut; mL2 += (mL1 - mL2) * cut;
        float leak = (mixd - mL1) * 0.05f * (0.3f + load);  // a thin edge always gets past the silencer
        float e = std::tanh((mL2 + leak) * (0.8f + 0.5f * load));
        // air being sucked in, and the valvetrain or injectors ticking over
        float suck = svf(rng.n() * (0.3f + push), in1, in2, 2.f * std::sin(PI * (420.f + rpm * 0.16f) / sr), 0.8f);
        float tickN = svf(rng.n() * push * push, clat1, clat2, 2.f * std::sin(PI * (kind == (int)EngineKind::Diesel ? 1900.f : 3600.f) / sr), 0.35f);
        out += (e * 0.62f + suck * sp.intake * load * load * n * 0.30f + tickN * sp.clatter * 0.35f) * sp.vol * on * (0.42f + 0.58f * std::max(load, n * 0.6f));
    }

    // ---- tyres on the road
    if (speed > 0.5f) {
        float v = saturate(speed / 45.f), w = rng.n();
        road1 += (w - road1) * (0.035f + 0.10f * v); road2 += (road1 - road2) * 0.010f; road3 += (w - road3) * 0.35f;
        out += (road1 - road2) * v * std::sqrt(v) * 1.1f * (1.f + rough * 0.8f);
        if (wet > 0.05f) out += (w - road3) * wet * v * 0.10f; // spray
        if (rough > 0.02f) { // stones and dirt flicked up
            if (rng.f() < (40.f + 900.f * v) / sr) grit = rng.range(0.2f, 1.f) * (rng.f() < 0.5f ? 1.f : -1.f);
            svf(grit * (0.5f + 0.5f * w), grit1, grit2, 2.f * std::sin(PI * 1700.f / sr), 0.9f);
            grit *= 0.985f;
            out += grit2 * rough * (0.12f + v) * 0.55f;
        }
    }
    // ---- tyres sliding: rubber sticking and letting go hundreds of times a second, never quite steadily
    if (slip > 0.12f) {
        float s = saturate((slip - 0.12f) / 0.7f), dry = (1.f - 0.85f * wet) * (1.f - rough);
        sqWob += (rng.n() - sqWob) * 0.0009f;
        float y = 0;
        static const float PITCH[3] = {1.f, 1.31f, 0.79f}, TONE[3] = {1050.f, 1720.f, 2650.f};
        for (int i = 0; i < 3; i++) {
            sqJit[i] += (rng.n() - sqJit[i]) * 0.012f;
            sqAmp[i] += (std::fabs(rng.n()) - sqAmp[i]) * 0.0016f;
            float f = (560.f + 330.f * s + speed * 3.f) * PITCH[i] * (1.f + sqJit[i] * 0.55f + sqWob * 1.6f);
            sqPh[i] += f * doppler / sr;
            if (sqPh[i] >= 1.f) sqPh[i] -= 1.f;
            float saw = sqPh[i] < 0.82f ? sqPh[i] / 0.82f * 2.f - 1.f : 1.f - (sqPh[i] - 0.82f) / 0.18f * 2.f; // grips slowly, lets go fast
            y += svf(saw * (0.3f + 1.4f * sqAmp[i]) * (1.f + 0.35f * rng.n()), sq1[i], sq2[i], 2.f * std::sin(PI * TONE[i] / sr), 0.55f);
        }
        float rub = svf(rng.n(), scrub1, scrub2, 2.f * std::sin(PI * (900.f + 900.f * s) / sr), 1.1f);
        out += y * dry * s * s * 0.105f + rub * s * lerpf(0.13f, 0.20f, wet) * (0.4f + saturate(speed / 20.f));
    }
    return out;
}
