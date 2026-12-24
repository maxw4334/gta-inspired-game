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
constexpr float SYNTH = 0.62f, RECORDED = 1.0f; // how much of each makes the engine
inline float svf(float x, float& lo, float& band, float f, float q) { lo += f * band; band += f * (x - lo - q * band); return band; }
} // namespace

// Which recordings stand behind each engine, by the speed they were made at.
struct Take { int loop; float rpm; };
constexpr int TAKES = 4;
const Take BANKS[(int)EngineKind::COUNT][TAKES] = {
    {{ENG_IDLE, 1240}, {ENG_LOW, 2046}, {ENG_MID, 3200}, {ENG_HIGH, 3730}},
    {{ENG_IDLE, 1240}, {ENG_LOW, 2046}, {ENG_MID, 3200}, {ENG_HIGH, 3730}},
    {{ENG_IDLE, 1240}, {ENG_V8LOW, 1976}, {ENG_V8MID, 3348}, {ENG_HIGH, 4200}},
    {{ENG_IDLE, 1240}, {ENG_V8LOW, 1976}, {ENG_V8MID, 3348}, {ENG_HIGH, 4400}},
    {{ENG_BUS, 700}, {ENG_BUS, 900}, {ENG_LOW, 1900}, {ENG_LOW, 2300}},
};

void EngineSound::init(float s, uint32_t seed, const Sample* l) { sr = s; rng = Rng(seed); loops = l; }

float EngineSound::play(Play& p) {
    p.vol += (p.to - p.vol) * (p.to < p.vol ? p.fade : 0.0012f);
    if (p.id < 0 || p.vol < 0.0005f) return 0;
    const Sample& s = loops[p.id];
    if (!s.ready.load(std::memory_order_acquire) || s.frames < 2) return 0;
    if (p.at >= s.frames) p.at = std::fmod(p.at, (double)s.frames);
    int i = (int)p.at, j = i + 1 < s.frames ? i + 1 : 0;
    float f = (float)(p.at - i), x = s.pcm[i * s.channels] + (s.pcm[j * s.channels] - s.pcm[i * s.channels]) * f;
    p.at += p.inc * s.rate / sr;
    return x * p.vol * (1.f / 32768.f);
}

void EngineSound::setKind(EngineKind k) {
    kind = (int)k; nextCyl = 0; phase = 0; rpm = 0; on = 0; load = 0; slip = 0; speed = 0; scrapeNow = 0;
    for (Play* p : {&eng[0], &eng[1], &eng[2], &skid[0], &skid[1], &dirt, &grind}) *p = Play{};
}

void EngineSound::control(float r, float l, float v, float s, float br, float w, bool off, float scr, float dop, float dt) {
    const Spec& sp = SPECS[kind];
    auto ease = [&](float& a, float b, float rate) { a += (b - a) * (1.f - std::exp(-dt * rate)); };
    ease(on, r > 50.f ? 1.f : 0.f, 7.f);
    if (r > 50.f) ease(rpm, r, rpm < 100.f ? 200.f : 28.f);
    ease(load, saturate(l), l > load ? 16.f : 9.f);
    ease(speed, v, 8.f); ease(slip, saturate(s), 14.f); ease(doppler, dop, 20.f); ease(wet, w, 3.f); ease(rough, off ? 1.f : 0.f, 8.f);
    float n = saturate(rpm / sp.redline);
    // recordings: the two takes made nearest this engine speed, each run faster or slower to match it
    const Take* bank = BANKS[kind];
    int lo = 0; while (lo + 2 < TAKES && rpm > bank[lo + 1].rpm) lo++;
    float mixd = saturate(std::log(std::max(rpm, 100.f) / bank[lo].rpm) / std::log(bank[lo + 1].rpm / bank[lo].rpm));
    float full = on * sp.vol * (0.24f + 0.85f * load + 0.60f * n);
    for (int i = 0; i < 2; i++) {
        int want = lo + i; Play& p = eng[want % 2];
        int id = bank[want].loop;
        if (p.id != id) { if (p.vol > 0.004f) { p.to = 0; continue; } p.id = id; p.at = rng.f() * 20000.0; }
        p.inc = rpm / bank[want].rpm * dop;
        p.to = full * std::sqrt(i ? mixd : 1.f - mixd);
    }
    // squeals: a fresh take each time a slide starts
    float s1 = saturate((slip - 0.10f) / 0.7f), dry = (1.f - 0.88f * wet) * (1.f - rough);
    if (skid[0].vol < 0.002f && s1 > 0) { int a = rng.irange(0, 3); skid[0].id = SKID1 + a; skid[1].id = SKID1 + (a + rng.irange(1, 3)) % 4; skid[0].at = rng.f() * 40000.0; skid[1].at = rng.f() * 40000.0; }
    sqWob += (rng.n() * 0.030f - sqWob) * (1.f - std::exp(-dt * 2.5f));
    ease(brake, saturate(br), br > brake ? 22.f : 10.f);
    float tone = (0.70f + 0.12f * s1 + 0.24f * saturate(speed / 26.f) + sqWob) * dop; // drops as the car slows
    skid[0].fade = skid[1].fade = 0.00022f; // and dies away instead of being cut off
    skid[0].inc = tone; skid[1].inc = tone * 0.84f;
    float going = saturate(speed / 7.f);
    skid[0].to = s1 * std::sqrt(s1) * dry * 1.15f * going; skid[1].to = s1 * s1 * dry * 0.35f * going; // the second only thickens a hard slide: two equal ones beat against each other
    dirt.id = SKID_DIRT; dirt.inc = (0.85f + 0.25f * saturate(speed / 25.f)) * dop; dirt.to = s1 * rough * 1.8f;
    ease(scrapeNow, saturate(scr), scr > scrapeNow ? 25.f : 8.f);
    grind.id = SCRAPE; grind.inc = (0.8f + 0.3f * saturate(speed / 30.f) + sqWob) * dop; grind.to = scrapeNow * 2.2f;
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
        out += (e * 0.62f + suck * sp.intake * load * load * n * 0.30f + tickN * sp.clatter * 0.35f) * sp.vol * on * (0.42f + 0.58f * std::max(load, n * 0.6f)) * SYNTH;
        float rec = play(eng[0]) + play(eng[1]);
        engLp += (rec - engLp) * std::min(1.f, cut * 2.2f);      // the silencer again: closed off the throttle
        out += (engLp * 0.75f + rec * 0.25f) * RECORDED;
    }

    // ---- tyres on the road
    if (speed > 0.5f) {
        float v = saturate(speed / 45.f), w = rng.n();
        road1 += (w - road1) * (0.035f + 0.10f * v); road2 += (road1 - road2) * 0.010f; road3 += (w - road3) * 0.35f;
        roadLp += (road1 - road2 - roadLp) * (0.05f + 0.10f * v + 0.3f * rough); // a hum on tarmac; the hiss only comes with dirt
        out += roadLp * v * std::sqrt(v) * 1.05f * (1.f + rough * 0.8f);
        if (wet > 0.05f) out += (w - road3) * wet * v * 0.10f; // spray
        if (rough > 0.02f) { // stones and dirt flicked up
            if (rng.f() < (40.f + 900.f * v) / sr) grit = rng.range(0.2f, 1.f) * (rng.f() < 0.5f ? 1.f : -1.f);
            svf(grit * (0.5f + 0.5f * w), grit1, grit2, 2.f * std::sin(PI * 1700.f / sr), 0.9f);
            grit *= 0.985f;
            out += grit2 * rough * (0.12f + v) * 0.55f;
        }
    }
    // ---- tyres sliding: two recorded squeals at slightly different speeds, over the rush of rubber being rubbed away
    if (slip > 0.10f || skid[0].vol > 0.001f || dirt.vol > 0.001f) {
        float s = saturate((slip - 0.10f) / 0.7f);
        float rub = svf(rng.n(), scrub1, scrub2, 2.f * std::sin(PI * (420.f + 380.f * s) / sr), 1.0f);
        rubLp += (rub - rubLp) * 0.12f;
        out += play(skid[0]) + play(skid[1]) + play(dirt) + rubLp * s * lerpf(0.26f, 0.22f, wet) * (0.4f + saturate(speed / 20.f));
    }
    // ---- brakes: no squeal. Blocks of rubber gripping and letting go some twelve times a second as the anti-lock works,
    // a growl through the body, and the pads rubbing as it comes to rest.
    if (brake > 0.01f && speed > 0.15f) {
        float v = saturate(speed / 22.f), hard = saturate((brake - 0.45f) / 0.45f) * saturate((speed - 2.f) / 5.f);
        absPh += absHz / sr;
        if (absPh >= 1.f) { absPh -= 1.f; absHz = rng.range(10.5f, 15.f); brakeOn = rng.range(0.55f, 1.f); }
        float grab = absPh < 0.55f ? std::sin(absPh / 0.55f * PI) : 0.f;
        absEnv += (grab * brakeOn - absEnv) * 0.004f;
        float w = rng.n();
        float low = svf(w, b1, b2, 2.f * std::sin(PI * (130.f + 90.f * v) / sr), 0.55f);          // through the floor
        float mid = svf(w, b3, b4, 2.f * std::sin(PI * (430.f + 420.f * v) / sr), 0.75f);         // tread on tarmac
        float edge = svf(w, b5, b6, 2.f * std::sin(PI * (1150.f + 500.f * v) / sr), 0.9f);        // the rasp on top
        float tyre = lerpf(0.30f, 1.f, hard) * (1.f - hard * 0.48f + hard * 0.85f * absEnv);
        float dryK = 1.f - 0.55f * wet, amt = brake * brake * (0.25f + 0.75f * v);
        float b = (low * 0.55f + mid * 0.42f * dryK + edge * 0.13f * dryK * (0.3f + hard)) * tyre * amt;
        brLp += (b - brLp) * 0.35f;
        out += brLp * 2.3f * (1.f - 0.6f * rough);
        float rest = brake * (1.f - saturate(speed / 5.f)) * saturate(speed / 0.8f);               // the last few metres
        padPh += (58.f + speed * 9.f) / sr; if (padPh >= 1.f) padPh -= 1.f;
        out += (low * 0.5f + std::sin(padPh * 2 * PI) * (0.5f + 0.5f * w) * 0.08f) * rest;
    }
    if (scrapeNow > 0.004f) out += play(grind);
    return out;
}
