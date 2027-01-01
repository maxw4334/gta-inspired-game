#include "audio/engine_sound.h"
#include "audio/engine_takes.h"

namespace {
struct Spec { float pops, vol; int cyl; float turbo; bool airBrakes; };
const Spec SPECS[(int)EngineKind::COUNT] = {
    {0.f, 0.92f, 4, 0, false}, {0.f, 0.95f, 6, 0, false}, {0.f, 1.f, 6, 0, false}, {1.f, 1.14f, 8, 0, false}, {0.25f, 1.f, 8, 0, false},
    {0.15f, 1.08f, 8, 0, false}, {1.f, 1.04f, 8, 0, false}, {0.f, 1.f, 4, 0.7f, false}, {0.f, 1.2f, 6, 1.f, true}};
inline float svf(float x, float& lo, float& band, float f, float q) { lo += f * band; band += f * (x - lo - q * band); return band; }
// a smooth curve through four samples: straight lines between them would dull the top and add a hiss of their own
inline float curve(const int16_t* s, double at) {
    int i = (int)at; float f = (float)(at - i), a = s[i - 1], b = s[i], c = s[i + 1], d = s[i + 2];
    return b + 0.5f * f * (c - a + f * (2.f * a - 5.f * b + 4.f * c - d + f * (3.f * (b - c) + d - a)));
}
} // namespace

const EngineVoice ENGINE_VOICES[(int)EngineKind::COUNT] = {
    {820, 6400, 1.06f, 1.10f}, {680, 5400, 0.94f, 1.04f}, {660, 5200, 0.92f, 0.92f}, {700, 6300, 0.90f, 0.95f}, {680, 6000, 0.96f, 1.f},
    {580, 4600, 0.84f, 0.84f}, {950, 8000, 1.14f, 1.16f}, {760, 4200, 0.88f, 0.98f}, {560, 2900, 0.72f, 0.66f}};
static_assert(sizeof(ENGINE_TAKES) / sizeof(ENGINE_TAKES[0]) == (size_t)EngineKind::COUNT, "run tools/engine_synth and engine_takes.py again");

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

void EngineSound::setKind(EngineKind k, uint64_t key) {
    kind = (int)k; rpm = 0; on = 0; load = 0; slip = 0; speed = 0; scrapeNow = 0; crackle = pop = 0; spool = air = 0; at = pull = gain = 0;
    uint32_t h = (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 32); // the same car always sounds the same
    size = 0.955f + 0.09f * ((h & 1023) / 1023.f); tone = ((h >> 10) & 1023) / 1023.f;
    crank = ((h >> 20) & 1023) / 64.0;
    for (Play* p : {&skid[0], &skid[1], &dirt, &grind}) *p = Play{};
}

void EngineSound::control(float r, float l, float v, float s, float br, float w, bool off, float scr, float dop, float dt, float mot, int surface) {
    { const auto& M = AudioMaterials::get(); const auto& q = M.road[surface >= 0 && surface < SURFACES ? surface : 0]; const float k = 1.f - std::exp(-dt * 3.f / M.fade); roll += (q.roll - roll) * k; hiss += (q.hiss - hiss) * k; gritW += (q.grit - gritW) * k; squeal += (q.squeal - squeal) * k; joints += ((surface == SURF_CONCRETE ? 1.f : 0.f) - joints) * k; }
    const Spec& sp = SPECS[kind];
    auto ease = [&](float& a, float b, float rate) { a += (b - a) * (1.f - std::exp(-dt * rate)); };
    ease(motorOn, mot >= 0.f ? 1.f : 0.f, 5.f); ease(motorLoad, std::max(mot, 0.f), 9.f);
    ease(on, r > 50.f ? 1.f : 0.f, 7.f);
    if (r > 50.f) ease(rpm, r, rpm < 100.f ? 200.f : 28.f);
    ease(load, saturate(l), l > load ? 16.f : 9.f);
    ease(speed, v, 8.f); ease(slip, saturate(s), 14.f); ease(doppler, dop, 20.f); ease(wet, w, 3.f); ease(rough, off ? 1.f : 0.f, 8.f);
    float n = saturate(rpm / ENGINE_VOICES[kind].redline);
    // where this speed falls among the takes, and how far towards the pulling ones
    const float inv = 1.f / std::max(1.f, dt * sr);
    if ((huntTo -= dt) <= 0) { huntTo = rng.range(0.12f, 0.5f); hunt = rng.n() * 0.012f; }
    float want = rpm * (1.f + hunt * (1.f - saturate(n * 3.f - 0.3f)));
    const EngineTake* tk = ENGINE_TAKES[kind]; const int last = ENGINE_TAKE_COUNT[kind] - 1;
    float near1 = clampf(want / size, tk[0].rpm, tk[last].rpm); // a bigger engine breathes as if turning slower
    int lo = 0; while (lo + 1 < last && near1 > tk[lo + 1].rpm) lo++;
    float place = lo + std::log(near1 / tk[lo].rpm) / std::log(tk[lo + 1].rpm / tk[lo].rpm);
    // at the red line the spark is cut and let back in, over and over
    float drive = load;
    if (n > 0.985f && load > 0.4f && std::fmod(crank * 0.25, 1.0) > 0.55) drive *= 0.15f;
    if (gain <= 0.f) { at = place; pull = drive; spin = want; }
    atStep = (place - at) * inv; pullStep = (drive - pull) * inv; spinStep = (want - spin) * inv;
    gainStep = (on * sp.vol * (0.30f + 0.80f * drive + 0.62f * n) - gain) * inv;
    // the turbo takes a moment to spin up; a heavy truck's brakes let their air go as it comes to a stand
    ease(spool, sp.turbo * drive * saturate(n * 1.5f - 0.15f), drive > 0.3f ? 1.8f : 2.6f);
    if (sp.airBrakes && spd0 > 0.6f && v <= 0.6f && air < 0.02f) air = 1.f;
    spd0 = v; air *= std::exp(-dt * (air > 0.6f ? 2.f : 7.f));
    // lifting off at speed leaves fuel to burn in the pipe
    if (throttleWas > 0.55f && l < 0.15f && n > 0.45f) crackle = sp.pops * saturate(n * 1.3f - 0.2f);
    throttleWas = l < 0.15f ? 0.f : std::max(l, throttleWas - dt * 2.f);
    crackle = load > 0.45f ? 0.f : crackle * std::exp(-dt * 1.3f);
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
}

float EngineSound::engine() {
    const Spec& sp = SPECS[kind];
    const Sample& s = loops[ENG_FIRST + kind];
    at += atStep; pull += pullStep; gain += gainStep; spin += spinStep;
    crank += spin * doppler / (120.0 * sr);
    if (gain < 0.0005f || !s.ready.load(std::memory_order_acquire)) return 0;
    const EngineTake* tk = ENGINE_TAKES[kind];
    int i = std::min(std::max((int)at, 0), ENGINE_TAKE_COUNT[kind] - 2);
    float f = saturate(at - i), x = 0;
    const float even = 1.f / std::sqrt(1.f - 0.9f * f * (1.f - f)); // two takes only half agree: hold the level through the blend
    for (int j = 0; j < 2; j++) {
        const EngineTake& t = tk[i + j];
        float w = j ? f : 1.f - f; if (w < 0.002f) continue;
        if (std::max(t.on, t.off) + t.frames + 2 >= s.frames) continue;
        double turns = crank / t.cycles, p = (turns - std::floor(turns)) * t.frames;
        float y = 0;
        if (pull > 0.01f) y += curve(&s.pcm[t.on], p) * pull;
        if (pull < 0.99f) y += curve(&s.pcm[t.off], p) * (1.f - pull);
        x += y * w * even;
    }
    x *= 1.f / 32768.f;
    toneLp += (x - toneLp) * 0.22f; x += (toneLp - x) * tone * 0.5f; // some cars are duller than others
    // crackle comes with the firings, now one, now three in a row
    int b = (int)std::fmod(crank * sp.cyl, 64.0);
    if (b != beat) { beat = b; if (crackle > 0.02f && rng.f() < crackle * 0.30f) pop = rng.range(0.35f, 1.f) * std::min(1.f, crackle * 1.6f); }
    if (pop > 0.001f) {
        popN += (rng.n() - popN) * 0.5f; float hit = pop * pop * popN; pop *= 1.f - 190.f / sr;
        x += svf(hit, pop1, pop2, 2.f * std::sin(PI * 190.f / sr), 0.5f) * 0.55f + svf(hit, pop3, pop4, 2.f * std::sin(PI * 820.f / sr), 0.8f) * 0.40f;
    }
    x *= gain;
    if (spool > 0.004f) { // a thin whistle in a rush of air
        whine += (1900.f + 5200.f * spool) * doppler / sr; if (whine >= 1.f) whine -= 1.f;
        x += (std::sin(whine * 2 * PI) * 0.010f + rng.n() * 0.012f) * spool * spool * on;
    }
    if (air > 0.004f) { float w = rng.n(); airLp += (w - airLp) * 0.25f; x += (w - airLp) * air * 0.10f; }
    return x;
}

// No recording behind it: three orders of the motor's turning, louder the harder it works, and below 30 km/h, where the tyres
// make no noise yet, a soft chord that climbs with speed (what the law in the US asks of quiet cars).
float EngineSound::motorVoice() {
    if (motorOn < 0.002f) return 0;
    auto turn = [&](float& ph, float hz) { ph += hz * doppler / sr; if (ph >= 1.f) ph -= std::floor(ph); return std::sin(ph * 2 * PI); };
    const float v = speed * size, going = saturate(speed / 6.f), high = saturate(speed / 38.f), work = 0.22f + 0.78f * motorLoad;
    float x = (turn(mph1, 34.f * v + 20.f) * 0.030f + turn(mph2, 61.f * v + 30.f) * 0.016f * (1.f - 0.5f * high) + turn(mph3, 102.f * v + 40.f) * 0.008f * (1.f - 0.8f * high)) * work * going;
    if (const float low = saturate((9.6f - speed) / 1.6f); low > 0) {
        const float up = 1.f + 0.035f * speed, base = 262.f * lerpf(0.92f, 1.10f, tone) * up;
        x += (turn(hum1, base) * 0.016f + turn(hum2, base * 1.498f) * 0.011f + turn(hum3, base * 2.006f) * 0.006f) * low * (0.55f + 0.45f * going);
    }
    return x * motorOn * 1.5f;
}

float EngineSound::tick() {
    float out = engine() + motorVoice();

    // ---- tyres on the road
    if (speed > 0.5f) {
        float v = saturate(speed / 45.f), w = rng.n();
        road1 += (w - road1) * (0.035f + 0.10f * v); road2 += (road1 - road2) * 0.010f; road3 += (w - road3) * 0.35f;
        roadLp += (road1 - road2 - roadLp) * (0.05f + 0.10f * v + 0.3f * rough); // a hum on tarmac; the hiss only comes with dirt
        out += roadLp * v * std::sqrt(v) * 1.05f * roll * (1.f + rough * 0.8f) * (1.f + 0.35f * motorOn * (1.f - on)); // with no engine running there is nothing to cover the tyres
        out += (w - road3) * (hiss - 0.15f * (1.f - wet)) * v * (0.018f + 0.085f * wet); // the tread on the grain of the road; on a wet one, spray
        if (joints > 0.02f && speed > 3.f) { // slabs: a knock from the front wheels and one from the back at every seam
            const float was = jointAt; jointAt += speed / (sr * 5.2f); if (jointAt >= 1.f) jointAt -= 1.f; const float back = 2.8f / 5.2f; if (jointAt < was || (was < back && jointAt >= back)) joint = 1.f;
            if (joint > 0.002f) { joint *= 1.f - 70.f / sr; jLp += (w * joint - jLp) * 0.035f; out += jLp * joints * std::min(1.f, 0.25f + v) * 0.9f; } }
        if (const float stones = std::max(rough * 0.35f, gritW); stones > 0.03f) { // stones and dirt flicked up
            if (rng.f() < (40.f + 900.f * v) * std::min(1.f, 0.15f + stones) / sr) grit = rng.range(0.2f, 1.f) * (rng.f() < 0.5f ? 1.f : -1.f);
            svf(grit * (0.5f + 0.5f * w), grit1, grit2, 2.f * std::sin(PI * 1700.f / sr), 0.9f);
            grit *= 0.985f;
            out += grit2 * stones * (0.12f + v) * 0.55f;
        }
    }
    // ---- tyres sliding: two recorded squeals at slightly different speeds, over the rush of rubber being rubbed away
    if (slip > 0.10f || skid[0].vol > 0.001f || dirt.vol > 0.001f) {
        float s = saturate((slip - 0.10f) / 0.7f);
        float rub = svf(rng.n(), scrub1, scrub2, 2.f * std::sin(PI * (420.f + 380.f * s) / sr), 1.0f);
        rubLp += (rub - rubLp) * 0.12f;
        out += (play(skid[0]) + play(skid[1])) * squeal + play(dirt) + rubLp * s * lerpf(0.26f, 0.22f, wet) * (0.4f + saturate(speed / 20.f));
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
