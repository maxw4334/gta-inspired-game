#include "audio/audio.h"
#include "audio/engine_sound.h"
#include "audio/vorbis.h"
#include "miniaudio.h"
#include "audio/radio.h"
#include "audio/radio_chain.h"
#include "core/settings.h"
#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <filesystem>
#include <vector>
#include <set>

namespace {
constexpr float SOUND_SPEED = 343.f;

struct SfxDef {
    const char* file; int variants;
    float vol;
    float ref;     // metres at which it is at full loudness
    float reach;   // not played past this
    float send;    // share that feeds the echo
    float jitter;  // random pitch spread
    float duck;    // how much it pushes the background down
};
const SfxDef DEFS[(int)Sfx::COUNT] = {
    {"pistol", 4, 0.95f, 9.f, 700.f, 0.55f, 0.03f, 0.5f},
    {"smg", 5, 0.80f, 8.f, 600.f, 0.45f, 0.04f, 0.35f},
    {"shotgun", 3, 1.05f, 11.f, 900.f, 0.6f, 0.03f, 0.6f},
    {"rifle", 4, 1.05f, 12.f, 1000.f, 0.6f, 0.03f, 0.6f},
    {"click", 0, 0.30f, 2.f, 20.f, 0.05f, 0.03f, 0},
    {"reload_mag", 0, 0.45f, 2.f, 30.f, 0.08f, 0.02f, 0},
    {"reload_pistol", 0, 0.45f, 2.f, 30.f, 0.08f, 0.02f, 0},
    {"reload_shell", 0, 0.40f, 2.f, 30.f, 0.08f, 0.05f, 0},
    {"rack", 0, 0.45f, 2.f, 30.f, 0.08f, 0.03f, 0},
    {"whiz", 3, 0.55f, 2.5f, 20.f, 0.10f, 0.10f, 0.15f},
    {"explosion", 0, 1.30f, 26.f, 1600.f, 0.7f, 0.06f, 0.8f},
    {"thunder_near", 4, 1.10f, 1e6f, 1e9f, 0.25f, 0.05f, 0.8f},
    {"thunder_mid", 3, 0.75f, 1e6f, 1e9f, 0.2f, 0.07f, 0.4f},
    {"thunder_far", 3, 0.50f, 1e6f, 1e9f, 0.1f, 0.10f, 0},
    {"wave", 4, 0.42f, 1e6f, 1e9f, 0.02f, 0.08f, 0},
    {"door_open", 0, 0.40f, 3.f, 40.f, 0.12f, 0.04f, 0},
    {"door_close", 0, 0.70f, 3.f, 60.f, 0.18f, 0.04f, 0},
    {"car_start", 0, 0.40f, 3.f, 50.f, 0.12f, 0.05f, 0},
    {"handbrake", 0, 0.28f, 2.f, 15.f, 0.03f, 0.04f, 0},
    {"crash", 5, 0.95f, 8.f, 350.f, 0.4f, 0.07f, 0.4f},
    {"smash", 4, 1.20f, 12.f, 600.f, 0.5f, 0.06f, 0.7f},
    {"tyre_pop", 0, 0.95f, 8.f, 200.f, 0.4f, 0.06f, 0.3f},
    {"bump", 3, 0.75f, 5.f, 160.f, 0.25f, 0.08f, 0.1f},
    {"glass", 6, 0.55f, 4.f, 90.f, 0.2f, 0.06f, 0},
    {"hit_metal", 3, 0.50f, 4.f, 110.f, 0.2f, 0.10f, 0},
    {"hit_stone", 3, 0.42f, 4.f, 90.f, 0.2f, 0.12f, 0},
    {"punch", 3, 0.75f, 3.f, 40.f, 0.1f, 0.08f, 0},
    {"fall", 1, 0.55f, 3.f, 40.f, 0.1f, 0.10f, 0},
    {"step", 6, 0.20f, 2.f, 25.f, 0.10f, 0.07f, 0},
    {"step_soft", 4, 0.16f, 2.f, 20.f, 0.02f, 0.08f, 0},
    {"cash", 0, 0.35f, 2.f, 20.f, 0.f, 0.02f, 0},
    {"chime", 0, 0.30f, 2.f, 20.f, 0.f, 0.f, 0},
    {"honk", 0, 0.42f, 7.f, 260.f, 0.25f, 0.02f, 0},
    {"honk_long", 0, 0.42f, 7.f, 260.f, 0.25f, 0.02f, 0},
};
enum LoopId { LOOP_RAIN, LOOP_CITY, LOOP_SWAMP, LOOP_HELI, LOOP_HORN, LOOPS };
const char* const LOOP_FILES[LOOPS] = {"rain", "city", "swamp", "heli", "horn"};

struct Voice {
    const Sample* s = nullptr;
    bool vehicle = false;
    double at = 0, inc = 1;
    int wait = 0;           // samples until the sound arrives
    float gl = 0, gr = 0, send = 0, cut = 1, lpL = 0, lpR = 0;
};

// Echo off walls: two direct slaps into a network of eight delays that blur into a tail.
struct Echo {
    static constexpr int N = 8, SLAP = 48000;
    const int LEN[N] = {1117, 1367, 1693, 1979, 2213, 2617, 3049, 3559};
    std::vector<float> d[N], slap;
    int p[N]{}, sp = 0;
    float lp[N]{}, g[N]{}, damp = 0.4f, slapGain = 0, tail = 0, slapLp = 0;
    int slapL = 4000, slapR = 5200;
    void init() { for (int i = 0; i < N; i++) d[i].assign(LEN[i], 0.f); slap.assign(SLAP, 0.f); set(0, 40, 48000); }
    void set(float enclosure, float size, float sr) {
        float t60 = 0.35f + enclosure * lerpf(0.5f, 1.5f, saturate(size / 45.f));
        for (int i = 0; i < N; i++) g[i] = std::pow(10.f, -3.f * LEN[i] / (t60 * sr));
        damp = lerpf(0.55f, 0.28f, saturate(size / 60.f));
        // in the open there is just one faint, late return from far off
        float far = enclosure < 0.15f ? 160.f : size;
        slapL = std::min(SLAP - 1, (int)(2.f * far / SOUND_SPEED * sr * 0.93f) + 200);
        slapR = std::min(SLAP - 1, (int)(2.f * far / SOUND_SPEED * sr * 1.11f) + 260);
        slapGain = lerpf(0.14f, 0.55f, enclosure);
        tail = enclosure * enclosure * 0.5f;
    }
    void tick(float in, float& l, float& r) {
        slapLp += (in - slapLp) * 0.35f;
        slap[sp] = slapLp;
        float a = slap[(sp + SLAP - slapL) % SLAP], b = slap[(sp + SLAP - slapR) % SLAP];
        sp = (sp + 1) % SLAP;
        float x[N], sum = 0;
        for (int i = 0; i < N; i++) { lp[i] += (d[i][p[i]] - lp[i]) * (1.f - damp); x[i] = lp[i] * g[i]; sum += x[i]; }
        float feed = (in * 0.4f + (a + b) * 0.35f) * 0.5f;
        for (int i = 0; i < N; i++) { d[i][p[i]] = feed * (i & 1 ? -1.f : 1.f) + x[i] - sum * (2.f / N) + 1e-18f; if (++p[i] >= LEN[i]) p[i] = 0; }
        l += (x[0] + x[2] - x[4] + x[6]) * tail + a * slapGain;
        r += (x[1] + x[3] - x[5] + x[7]) * tail + b * slapGain;
    }
};
} // namespace

const AudioMaterials& AudioMaterials::get() {
    static const AudioMaterials all = [] { AudioMaterials m; static const float W[WALLS][2] = {{1, 1}, {.76f, .42f}, {.51f, .22f}, {.55f, .31f}, {.58f, .27f}, {.23f, .065f}, {.29f, .09f}}; for (int i = 0; i < WALLS; i++) m.through[i] = {W[i][0], W[i][1]}; static const Road R[SURFACES] = {{1, .25f, .02f, 1}, {1.07f, .35f, .04f, .93f}, {1.15f, .10f, .95f, .14f}, {.82f, .18f, .55f, .03f}, {1.1f, 1, .05f, .52f}}; for (int i = 0; i < SURFACES; i++) m.road[i] = R[i]; // as it was, should the file be broken
        try { std::string t; if (!loadGameFile("data/audio_materials.json", t)) return m; const auto j = nlohmann::json::parse(t); for (int i = 1; i < WALLS; i++) if (j.at("barriers").contains(WALL_NAMES[i])) { const auto& g = j["barriers"][WALL_NAMES[i]].at("gain"); m.through[i] = {clampf(g.at(0).get<float>(), 0, 1), clampf(g.at(1).get<float>(), 0, 1)}; }
            for (int i = 0; i < SURFACES; i++) if (j.at("surfaces").contains(SURFACE_NAMES[i])) { const auto& q = j["surfaces"][SURFACE_NAMES[i]]; m.road[i] = {clampf(q.value("roll", 1.f), 0, 3), clampf(q.value("hiss", .25f), 0, 2), clampf(q.value("grit", 0.f), 0, 2), clampf(q.value("squeal", 1.f), 0, 2)}; } m.fade = clampf(j.value("crossfade_s", .15f), .02f, 2); } catch (const std::exception& e) { LOGE("data/audio_materials.json: %s", e.what()); } return m; }();
    return all;
}

class AudioMixer {
public:
    CarRadio radio;
    AudioLevels levels, targetLevels;
    float bodyBass = 0, bodyMid = 0;
    float sr = 48000;
    std::mutex lock;
    AudioScene next, sc;
    struct Event { Sfx s; vec3 pos; float vol, pitch, pan; bool ui; };
    std::shared_ptr<Sample> call; double callAt = 0; // a message over the police radio
    bool spatial = false; std::atomic<float> duckAsk{0}; // spatial: things with a place are played by OpenAL (spatial.inl), this mixes only what surrounds the listener
    std::vector<Event> queue, work;
    Sample bank[(int)Sfx::COUNT][6], loops[LOOPS];
    Sample carLoops[CARLOOPS];
    std::thread loader;
    std::atomic<bool> quit{false};

    void start(float rate) {
        sr = rate;
        echo.init();
        for (auto& c : cars) c.synth.init(sr, (uint32_t)(&c - cars) * 7919 + 17, carLoops);
        queue.reserve(64); work.reserve(64);
    }
    void load() {
        // short, common sounds first; the long beds can arrive a moment later
        for (int i = 0; i < (int)Sfx::COUNT && !quit; i++)
            for (int v = 0; v < std::max(1, DEFS[i].variants) && !quit; v++)
                loadOne(bank[i][v], DEFS[i].variants ? std::string(DEFS[i].file) + "_" + std::to_string(v + 1) : std::string(DEFS[i].file));
        for (int i = 0; i < CARLOOPS && !quit; i++) loadOne(carLoops[i], CARLOOP_FILES[i]);
        for (int i = 0; i < LOOPS && !quit; i++) loadOne(loops[i], LOOP_FILES[i]);
    }
    ~AudioMixer() { quit = true; if (loader.joinable()) loader.join(); }

    void mix(float* out, int frames) {
        bool fresh = false;
        if (std::unique_lock<std::mutex> g(lock, std::try_to_lock); g.owns_lock()) { sc = next; levels = targetLevels; work.swap(queue); fresh = true; }
        if (fresh) { for (auto& e : work) begin(e); work.clear(); }
        // work in short blocks so moving things glide
        while (frames > 0) { int n = std::min(frames, 64); block(out, n); out += n * 2; frames -= n; }
    }

private:
    friend class Spatial;
    struct Place { float gl = 0, gr = 0, cut = 1; }; // loudness in each ear and how much air dulls it
    struct CarSlot { EngineSound synth; uint64_t key = 0; CarSound c; float fade = 0, doppler = 1; Place now, to; float lpL = 0, lpR = 0; };
    struct SirenSlot { uint64_t key = 0; SirenSound c; float fade = 0, doppler = 1, lfo = 0, phase = 0, yelp = 0, b1 = 0, b2 = 0; Place now, to; float lpL = 0, lpR = 0; };
    struct LoopState { double at = 0; float vol = 0, lpL = 0, lpR = 0; };
    Voice voices[40];
    CarSlot cars[AUDIO_CARS];
    SirenSlot sirens[AUDIO_SIRENS];
    LoopState ls[LOOPS];
    Echo echo;
    Rng rng{991};
    Place planeNow, planeTo; float planeFade = 0, planeDoppler = 1, planePower = 0.3f, planeLp = 0; double planeA = 0, planeB = 0, jetA = 0; float jetLp = 0; int planeKey = 0; uint32_t planeSeed = 7;
    Place heliNow, heliTo; float heliFade = 0, heliDoppler = 1;
    float enclosure = 0, room = 40, duck = 0, duckTo = 0, muffle = 0, airSm = 0, windSm = 0, gust = 0.5f, gustTo = 0.5f, limit = 1;
    float air1 = 0, air2 = 0, w1L = 0, w1R = 0, w2L = 0, w2R = 0, howl1 = 0, howl2 = 0, bedL = 0, bedR = 0, dcL = 0, dcR = 0, pcL = 0, pcR = 0;
    double time = 0;
    static constexpr unsigned DOOR = 16384; std::vector<float> door = std::vector<float>(DOOR); unsigned doorAt = 0, doorRead = 0; float radioOut = 0;

public:
    static bool loadOne(Sample& s, const std::string& name) {
        std::string data; short* pcm = nullptr; int ch = 0, rate = 0;
        if (!loadGameFile(("data/sounds/" + name + ".ogg").c_str(), data)) { LOGE("Missing sound %s", name.c_str()); return false; }
        int n = stb_vorbis_decode_memory((const unsigned char*)data.data(), (int)data.size(), &ch, &rate, &pcm);
        if (n <= 0 || !pcm) { LOGE("Can't read sound %s", name.c_str()); return false; }
        s.pcm.assign(pcm, pcm + (size_t)n * ch);
        std::free(pcm);
        s.channels = ch; s.rate = (float)rate; s.frames = n;
        s.ready.store(true, std::memory_order_release);
        return true;
    }
    static void read(const Sample& s, double at, bool wrap, float& l, float& r) {
        int i = (int)at, j = i + 1;
        if (j >= s.frames) j = wrap ? 0 : i;
        float f = (float)(at - i);
        constexpr float K = 1.f / 32768.f;
        if (s.channels == 1) l = r = (s.pcm[i] + (s.pcm[j] - s.pcm[i]) * f) * K;
        else { l = (s.pcm[i * 2] + (s.pcm[j * 2] - s.pcm[i * 2]) * f) * K; r = (s.pcm[i * 2 + 1] + (s.pcm[j * 2 + 1] - s.pcm[i * 2 + 1]) * f) * K; }
    }
private:
    Place place(vec3 pos, float ref) const {
        vec3 d = pos - sc.ear;
        float dist = glm::length(d);
        float g = ref / (ref + std::max(0.f, dist - ref));
        float side = dist > 0.3f ? glm::dot(d / dist, sc.right) * saturate(dist / 3.f) : 0.f;
        float a = (side * 0.85f + 1.f) * PI * 0.25f;
        Place p;
        p.gl = std::cos(a) * 1.3f * g; p.gr = std::sin(a) * 1.3f * g;
        p.cut = 1.f - std::exp(-2.f * PI * (17000.f * std::exp(-dist / 130.f) + 350.f) / sr); // far things lose their edge
        return p;
    }
    float dopplerFor(vec3 pos, vec3 vel) const {
        vec3 d = pos - sc.ear; float dist = glm::length(d);
        if (dist < 1.f) return 1.f;
        d /= dist;
        return clampf((SOUND_SPEED + glm::dot(sc.vel, d)) / (SOUND_SPEED + glm::dot(vel, d)), 0.7f, 1.4f);
    }
    void begin(const Event& e) {
        const SfxDef& d = DEFS[(int)e.s];
        const Sample& s = bank[(int)e.s][d.variants ? rng.irange(0, d.variants - 1) : 0];
        if (!s.ready.load(std::memory_order_acquire)) return;
        float dist = e.ui ? 0.f : glm::length(e.pos - sc.ear);
        if (dist > d.reach) return;
        Voice* v = &voices[0]; float quiet = 1e9f;
        for (auto& c : voices) {
            if (!c.s) { v = &c; break; }
            float q = (c.gl + c.gr) * (1.f - (float)(c.at / c.s->frames));
            if (q < quiet) { quiet = q; v = &c; }
        }
        *v = Voice{};
        Place p;
        if (e.ui) { float a = (e.pan * 0.8f + 1.f) * PI * 0.25f; p.gl = std::cos(a) * 1.3f; p.gr = std::sin(a) * 1.3f; }
        else p = place(e.pos, d.ref);
        v->s = &s;
        v->vehicle = (e.s >= Sfx::DoorOpen && e.s <= Sfx::Bump) || e.s == Sfx::Honk || e.s == Sfx::HonkLong;
        v->inc = s.rate / sr * e.pitch * rng.range(1.f - d.jitter, 1.f + d.jitter);
        v->wait = dist > 6.f ? (int)(dist / SOUND_SPEED * sr) : 0;
        v->gl = p.gl * d.vol * e.vol; v->gr = p.gr * d.vol * e.vol; v->cut = p.cut;
        // the echo fades with distance more slowly than the sound itself
        v->send = e.ui ? 0.f : d.send * d.vol * e.vol * std::sqrt(d.ref / (d.ref + std::max(0.f, dist - d.ref)));
        if (d.duck > 0 && (v->vehicle ? levels.cars : levels.sfx)) duckTo = std::max(duckTo, d.duck * std::min(1.f, (v->gl + v->gr) * 0.6f));
    }
    void loopInto(int id, float vol, float cut, double inc, float& l, float& r, float gl = 1, float gr = 1) {
        const Sample& s = loops[id]; LoopState& st = ls[id];
        if (!s.ready.load(std::memory_order_acquire)) return;
        st.vol += (vol - st.vol) * 0.00012f * (id == LOOP_HORN ? 30.f : 1.f);
        if (st.vol < 0.0004f) return;
        float a, b; read(s, st.at, true, a, b);
        st.at += s.rate / sr * inc;
        while (st.at >= s.frames) st.at -= s.frames;
        st.lpL += (a - st.lpL) * cut; st.lpR += (b - st.lpR) * cut;
        l += st.lpL * st.vol * gl; r += st.lpR * st.vol * gr;
    }

    void carControl(int i, float bt) {
            CarSlot& s = cars[i]; const CarSound& c = sc.cars[i];
            if (s.key != c.key && s.fade < 0.004f) { s.key = c.key; s.c = c; if (c.key) s.synth.setKind(c.kind, c.key); s.now = place(c.pos, 4.5f); }
            bool live = s.key && s.key == c.key;
            if (live) { s.c = c; s.to = place(c.pos, i == 0 ? 7.f : 4.5f); s.doppler = i == 0 ? 1.f : (spatial ? 1.f : dopplerFor(c.pos, c.vel)); }
            s.fade += ((live ? 1.f : 0.f) - s.fade) * (1.f - std::exp(-bt * 9.f));
            if (s.fade < 0.002f && !live) s.fade = 0;
            s.synth.control(s.c.engineOn ? s.c.rpm : 0.f, s.c.load, s.c.speed, s.c.slip, s.c.brake, s.c.wet, s.c.offRoad, s.c.scrape, s.doppler, bt, s.c.engineOn ? s.c.motor : -1.f, s.c.surface);
    }
    float sirenLevel = 1;
    void sirenControl(int i, float bt) {
            if (i == 0) sirenLevel += (sc.sirenDuck - sirenLevel) * (1.f - std::exp(-bt * (sc.sirenDuck < sirenLevel ? 9.f : 2.5f)));
            SirenSlot& s = sirens[i]; const SirenSound& c = sc.sirens[i];
            if (s.key != c.key && s.fade < 0.004f) { s.key = c.key; s.now = place(c.pos, 16.f); s.lfo = rng.f(); }
            bool live = s.key && s.key == c.key;
            if (live) { s.c = c; s.to = place(c.pos, 16.f); s.doppler = (spatial ? 1.f : dopplerFor(c.pos, c.vel)); }
            s.yelp += ((s.c.yelp ? 1.f : 0.f) - s.yelp) * (1.f - std::exp(-bt * 2.f));
            s.fade += ((live ? 1.f : 0.f) - s.fade) * (1.f - std::exp(-bt * 5.f));
            if (s.fade < 0.002f && !live) s.fade = 0;
    }
    void planeControl(float bt) {
        { const bool same = sc.plane > 0 && (planeKey == sc.planeKey || planeFade < 0.02f); if (same) { planeKey = sc.planeKey; planeTo = place(sc.planePos, 26.f); planeDoppler = (spatial ? 1.f : dopplerFor(sc.planePos, sc.planeVel)); planePower += (sc.plane - planePower) * (1.f - std::exp(-bt * 2.f)); } planeFade += ((same ? 1.f : 0.f) - planeFade) * (1.f - std::exp(-bt * 2.5f)); }
    }
    void heliControl(float bt) {
        if (sc.heli) { heliTo = place(sc.heliPos, 32.f); }
        heliFade += ((sc.heli ? 1.f : 0.f) - heliFade) * (1.f - std::exp(-bt * 2.f));
    }
    float carRaw(CarSlot& s) {
                float x = s.synth.tick() * s.fade * 0.72f;
                if (&s == &cars[0]) {
                    // Emphasize low exhaust harmonics under load and soften upper buzz.
                    bodyBass += (x - bodyBass) * 0.036f;
                    bodyMid += (x - bodyMid) * 0.29f;
                    x = x * 0.63f + bodyMid * 0.29f + bodyBass * (0.10f + 0.19f * s.c.load);
                }
                return x;
    }
    float sirenRaw(SirenSlot& s) {
                s.lfo += (0.21f + s.yelp * 3.0f) / sr;
                if (s.lfo >= 1.f) s.lfo -= 1.f;
                float up = s.lfo < 0.42f ? 1.f - std::exp(-s.lfo * 7.f) : 0.947f * std::exp(-(s.lfo - 0.42f) * 5.2f);
                s.phase += (560.f + 960.f * up) * s.doppler / sr;
                if (s.phase >= 1.f) s.phase -= 1.f;
                float q = std::sin(s.phase * 2 * PI), x = std::tanh(q * 3.5f) + 0.18f * std::sin(s.phase * 4 * PI + 0.6f);
                float f = 2.f * std::sin(PI * 1500.f / sr); // the horn's own ring; nothing much below 500 Hz comes out
                s.b1 += f * s.b2; s.b2 += f * (x - s.b1 - 0.9f * s.b2);
                float y = (s.b2 * 0.8f + (x - s.b1) * 0.25f) * s.fade * 0.34f;
                return y * sirenLevel;
    }
    float planeRaw() {
                const double f = (34.0 + 58.0 * planePower) * planeDoppler / 48000.0; planeA += f; planeA -= std::floor(planeA); planeB += f * 0.503; planeB -= std::floor(planeB);
                planeSeed = planeSeed * 1664525u + 1013904223u; const float hiss = ((planeSeed >> 9) / 4194304.f - 1.f), p1 = (float)planeA, p2 = (float)planeB; const float blade = std::exp(-p1 * 7.f) * 1.6f - 0.23f, saw = p2 * 2.f - 1.f;
                planeLp += ((blade * 0.8f + saw * 0.34f + hiss * 0.20f * (0.4f + planePower) * (0.5f + 0.5f * (1.f - p1))) - planeLp) * 0.16f; float x = planeLp * planeFade * (0.22f + 0.42f * planePower);
                if (sc.planeJet) { // no blades to hear: a rush of air, and the turbine singing over it
                    jetA += (900.0 + 2300.0 * planePower) * planeDoppler / 48000.0; jetA -= std::floor(jetA); jetLp += (hiss - jetLp) * (0.05f + 0.12f * planePower); x = (jetLp * (0.7f + 1.5f * planePower) + std::sin((float)jetA * 6.2831853f) * 0.05f * (1.2f - planePower)) * planeFade * (0.25f + 0.45f * planePower); }
                return x;
    }

    void block(float* out, int n) {
        float music[64 * 2]; // mix() splits the callback into at most 64 frames
        radio.read(music, unsigned(n));
        const float carsGain = AudioLevels::gain(levels.cars), fx = AudioLevels::gain(levels.sfx);
        const float musicGain = AudioLevels::gain(levels.music);
        float bt = n / sr;
        enclosure += (sc.enclosure - enclosure) * (1.f - std::exp(-bt * 1.5f));
        room += (sc.roomSize - room) * (1.f - std::exp(-bt * 1.5f));
        muffle += (sc.muffle - muffle) * (1.f - std::exp(-bt * 6.f));
        echo.set(enclosure, room, sr);
        if ((gustTo - gust) * (gustTo - gust) < 0.002f) gustTo = rng.range(0.15f, 1.f);
        gust += (gustTo - gust) * bt * 0.7f;
        if (!spatial) { for (int i = 0; i < AUDIO_CARS; i++) carControl(i, bt); for (int i = 0; i < AUDIO_SIRENS; i++) sirenControl(i, bt); planeControl(bt); heliControl(bt); }
        if (const float ask = duckAsk.exchange(0); ask > 0) duckTo = std::max(duckTo, ask);
        duckTo *= std::exp(-bt * 3.5f);
        const float glide = 1.f / n * 0.25f;
        const float bedCut = lerpf(1.f, 0.09f, muffle), bedVol = lerpf(1.f, 0.55f, muffle);
        const float rainInc = 1.0;
        auto step = [&](Place& a, const Place& b) { a.gl += (b.gl - a.gl) * glide; a.gr += (b.gr - a.gr) * glide; a.cut += (b.cut - a.cut) * glide; };

        for (int k = 0; k < n; k++) {
            float l = 0, r = 0, send = 0, bl = 0, br = 0; // l/r: things, bl/br: the background bed
            // ---- background
            loopInto(LOOP_RAIN, std::pow(sc.rain, 0.7f) * 0.75f, 1.f, rainInc, bl, br);
            loopInto(LOOP_CITY, sc.city * 0.30f, 0.6f, 1.0, bl, br);
            loopInto(LOOP_SWAMP, sc.swamp * 0.5f, 1.f, 1.0, bl, br);
            windSm += (sc.wind - windSm) * 0.00003f;
            if (windSm > 0.02f) { // weather wind: broad rush with a faint whistle that rises on the gusts
                float g = windSm * windSm * (0.35f + 0.9f * gust), c = 0.010f + 0.045f * windSm * gust;
                w1L += (rng.n() - w1L) * c; w1R += (rng.n() - w1R) * c; w2L += (w1L - w2L) * c * 3.f; w2R += (w1R - w2R) * c * 3.f;
                float f = 2.f * std::sin(PI * (380.f + 420.f * gust) / sr);
                howl1 += f * howl2; howl2 += f * (w1L * 0.5f - howl1 - 0.06f * howl2);
                bl += (w2L * 5.f + howl2 * 0.12f) * g; br += (w2R * 5.f + howl2 * 0.10f) * g;
            }
            bedL += (bl - bedL) * bedCut; bedR += (br - bedR) * bedCut;

            // ---- engines and tyres
            if (!spatial) for (auto& s : cars) {
                if (s.fade <= 0.f) continue;
                step(s.now, s.to);
                const float x = carRaw(s);
                s.lpL += (x - s.lpL) * s.now.cut; // one filter is enough: both ears hear the same distance
                l += s.lpL * s.now.gl; r += s.lpL * s.now.gr;
                send += s.lpL * (s.now.gl + s.now.gr) * 0.10f;
            }
            l *= carsGain; r *= carsGain; send *= carsGain;
            // ---- sirens: an amplifier driving a horn speaker, sweeping slowly or yelping up close
            if (!spatial) for (auto& s : sirens) {
                if (s.fade <= 0.f) continue;
                step(s.now, s.to);
                const float y = sirenRaw(s) * fx;
                s.lpL += (y - s.lpL) * s.now.cut;
                l += s.lpL * s.now.gl; r += s.lpL * s.now.gr;
                send += s.lpL * (s.now.gl + s.now.gr) * 0.35f;
            }
            if (!spatial && planeFade > 0.003f) { // a propeller: the beat of its blades, rich in overtones, over the engine's lower note and a wash of air
                step(planeNow, planeTo); const float x = planeRaw() * fx;
                l += x * planeNow.gl; r += x * planeNow.gr; send += x * (planeNow.gl + planeNow.gr) * 0.12f;
            }
            if (!spatial && heliFade > 0.003f) {
                step(heliNow, heliTo);
                float a = 0, b = 0;
                loopInto(LOOP_HELI, 0.8f, 0.9f, 1.0, a, b);
                float x = (a + b) * 0.5f * heliFade * fx;
                l += x * heliNow.gl; r += x * heliNow.gr; send += x * (heliNow.gl + heliNow.gr) * 0.15f;
            }
            {
                float a = 0, b = 0;
                loopInto(LOOP_HORN, sc.horn ? 0.30f : 0.f, 0.7f, sc.hornPitch, a, b);
                l += a * carsGain; r += b * carsGain; send += a * 0.5f * carsGain;
            }
            // ---- air tearing past at speed
            airSm += (sc.airSpeed - airSm) * 0.0001f;
            if (airSm > 4.f) {
                float v = saturate(airSm / 65.f);
                air1 += (rng.n() - air1) * (0.03f + 0.16f * v); air2 += (air1 - air2) * 0.012f;
                float x = (air1 - air2) * v * v * (1.15f + 0.9f * v); // roars past a hundred
                l += x * carsGain; r += x * 0.94f * carsGain;
            }
            // ---- everything that has happened
            for (auto& v : voices) {
                if (!v.s) continue;
                if (v.wait > 0) { v.wait--; continue; }
                float a, b; read(*v.s, v.at, false, a, b);
                v.at += v.inc;
                if (v.at >= v.s->frames - 1) { v.s = nullptr; continue; }
                v.lpL += (a - v.lpL) * v.cut; v.lpR += (b - v.lpR) * v.cut;
                float gain = v.vehicle ? carsGain : fx;
                l += v.lpL * v.gl * gain; r += v.lpR * v.gr * gain;
                send += (v.lpL + v.lpR) * 0.5f * v.send * gain;
            }
            if (!spatial) echo.tick(send, l, r);

            duck += (duckTo - duck) * (duckTo > duck ? 0.004f : 0.00006f);
            float bed = fx * bedVol * (1.f - 0.6f * duck);
            l += bedL * bed; r += bedR * bed;
            // keep the very lowest rumble out, then hold peaks under the ceiling without crushing the rest
            dcL += (l - dcL) * 0.0028f; dcR += (r - dcR) * 0.0028f;
            l = (l - dcL) * 0.85f; r = (r - dcR) * 0.85f;
            // Stereo source inside the vehicle, outside the environmental reverb.
            radioOut += (sc.radioOut - radioOut) * 0.0002f; // the music leaves the ears and stays with the car: see Spatial
            float musicLevel = musicGain * (1.f - 0.45f * duck);
            if (spatial) { door[doorAt % DOOR] = (music[k * 2] + music[k * 2 + 1]) * 0.5f * musicLevel * radioOut; doorAt++; }
            musicLevel *= 1.f - radioOut;
            if (call) { if (callAt >= call->frames - 1) call.reset(); else { float a, b; read(*call, callAt, false, a, b); callAt += call->rate / sr; l += a * fx * 0.9f; r += a * fx * 0.9f; } }
            l += music[k * 2] * musicLevel;
            r += music[k * 2 + 1] * musicLevel;
            float pk = std::max(std::fabs(l), std::fabs(r)) * limit;
            if (pk > 0.85f) limit += (0.85f / (pk / limit) - limit) * 0.12f; else limit += (1.f - limit) * 0.00012f;
            out[k * 2] = soft(l * limit); out[k * 2 + 1] = soft(r * limit);
            time += 1.0 / sr;
        }
    }
    static float soft(float x) { return std::fabs(x) < 0.7f ? x : std::copysign(0.7f + 0.3f * std::tanh((std::fabs(x) - 0.7f) / 0.3f), x); }
};

Audio::Audio() = default;
Audio::~Audio() { shutdown(); }

#include "audio/spatial.inl"

bool Audio::init() {
    mixer = std::make_unique<AudioMixer>();
    unsigned rate = 0;
    static const bool plain = getenv("BK_NO_OPENAL") || getenv("BK_AUDIO_DUMP");
    if (auto s = std::make_unique<Spatial>(*mixer); !plain && s->open(false)) { rate = s->rate; s->wallTo = &wallTo; spatial = std::move(s); }
    else { mixer->spatial = false;
    auto* dev = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 48000;
    cfg.dataCallback = [](ma_device* d, void* o, const void*, ma_uint32 n) {
        ((AudioMixer*)d->pUserData)->mix((float*)o, (int)n);
        // debug: BK_AUDIO_DUMP=file keeps the raw mix (48 kHz stereo floats)
        static FILE* dump = getenv("BK_AUDIO_DUMP") ? std::fopen(getenv("BK_AUDIO_DUMP"), "wb") : nullptr;
        if (dump) std::fwrite(o, 8, n, dump);
    };
    cfg.pUserData = mixer.get();
    cfg.performanceProfile = ma_performance_profile_low_latency;
    const ma_backend none = ma_backend_null; // with a dump there need be no sound card
    if ((getenv("BK_AUDIO_DUMP") ? ma_device_init_ex(&none, 1, nullptr, &cfg, dev) : ma_device_init(nullptr, &cfg, dev)) != MA_SUCCESS) { LOGE("Audio device init failed"); delete dev; mixer.reset(); return false; }
    mixer->start((float)dev->sampleRate);
    if (ma_device_start(dev) != MA_SUCCESS) { ma_device_uninit(dev); delete dev; mixer.reset(); return false; }
    device = dev; rate = dev->sampleRate; }
#ifdef SDL_PLATFORM_ANDROID
    const char* radioBase = SDL_GetAndroidExternalStoragePath();
#else
    const char* radioBase = SDL_GetBasePath();
#endif
    if (radioBase && *radioBase)
        mixer->radio.start(std::filesystem::u8path(radioBase) / "Radio", rate);
    else mixer->radio.status = CarRadio::Unavailable;
    mixer->loader = std::thread([m = mixer.get()] { m->load(); });
    LOGI("Audio: %u Hz, %s", rate, spatial ? "OpenAL Soft" : "plain stereo");
    return true;
}

void Audio::shutdown() {
    spatial.reset();
    if (device) { ma_device_uninit((ma_device*)device); delete (ma_device*)device; device = nullptr; }
    mixer.reset();
}

void Audio::pause(bool p) {
    if (spatial) { spatial->pause(p); return; }
    if (!device) return;
    if (p) ma_device_stop((ma_device*)device); else ma_device_start((ma_device*)device);
}

const char* Audio::radioStatus() const {
    if (!mixer) return "Audio device unavailable";
    if (!g_settings.radioEnabled) return "Radio off";
    if (!g_settings.levels.music) return "Music muted";
    switch (mixer->radio.status.load()) {
    case CarRadio::Empty: return "Radio: add WAV, MP3 or FLAC files";
    case CarRadio::Unavailable: return "Radio folder unavailable";
    case CarRadio::Invalid: return "Radio: files found but decoding failed";
    case CarRadio::Playing: return "Radio: shuffle ready";
    default: return "Radio: scanning when driving";
    }
}

bool Audio::radioTitle(std::string& title) const {
    title.clear(); if (!mixer || !g_settings.radioEnabled || !g_settings.levels.music) return false;
    if (mixer->radio.status == CarRadio::Playing) title = mixer->radio.title();
    return true;
}
const char* Audio::updateRadio(bool driving, bool toggle, bool left) {
    if (!mixer) return nullptr;
    if (driving && toggle) {
        g_settings.radioEnabled = !g_settings.radioEnabled;
        g_settings.save();
    }
    bool playing = driving && g_settings.radioEnabled;
    mixer->radio.enable(playing || (left && spatial && g_settings.radioEnabled)); // left running in a car one has got out of
    int status = playing ? int(mixer->radio.status.load()) : -1;
    bool changed = status != lastRadioStatus && status > CarRadio::Scanning;
    lastRadioStatus = status;
    return (driving && toggle) || (changed && status != CarRadio::Empty) ? radioStatus() : nullptr;
}

void Audio::setScene(const AudioScene& s) {
    { static bool told = false; bool ok = std::isfinite(s.ear.x + s.ear.y + s.ear.z + s.hornPitch + s.vel.x + s.vel.y + s.vel.z + s.airSpeed); int bad = -1; for (int i = 0; i < AUDIO_CARS; i++) if (!std::isfinite(s.cars[i].pos.x + s.cars[i].vel.x + s.cars[i].rpm + s.cars[i].speed + s.cars[i].slip + s.cars[i].load)) bad = i; if (!ok || bad >= 0) { if (!told) { told = true; LOGE("Sound scene refused: ear %.1f %.1f, horn %.2f, air %.1f, car %d", s.ear.x, s.ear.z, s.hornPitch, s.airSpeed, bad); } return; } }
    if (!mixer) return;
    { std::lock_guard<std::mutex> g(mixer->lock); mixer->next = s; mixer->targetLevels = g_settings.levels; }
    if (spatial) spatial->update(s);
}

void Audio::play(Sfx s, vec3 pos, float vol, float pitch) {
    if (!std::isfinite(pos.x + pos.y + pos.z + vol + pitch) || pitch <= 0.01f) { static int told = 0; if (told++ < 5) LOGE("Sound %d refused: at %.1f %.1f %.1f, volume %.2f, pitch %.2f", (int)s, pos.x, pos.y, pos.z, vol, pitch); return; } // a broken number would read outside the sample
    if (!mixer || vol <= 0.f) return;
    if (spatial && DEFS[(int)s].ref < 1e5f) { spatial->play(s, pos, vol, pitch); return; }
    std::lock_guard<std::mutex> g(mixer->lock);
    if (mixer->queue.size() < 60) mixer->queue.push_back({s, pos, vol, pitch, 0.f, false});
}

void Audio::playUI(Sfx s, float vol, float pitch, float pan) {
    if (!mixer || vol <= 0.f) return;
    std::lock_guard<std::mutex> g(mixer->lock);
    if (mixer->queue.size() < 60) mixer->queue.push_back({s, vec3(0), vol, pitch, pan, true});
}

float Audio::dispatch(const std::vector<std::string>& words, float vol) {
    if (!mixer) return 0; std::vector<std::vector<float>> in; constexpr float RATE = 24000; bool all = !words.empty(); std::string there;
    for (auto& w : words) if (!loadGameFile(("data/sounds/" + w + ".ogg").c_str(), there)) { all = false; static std::set<std::string> told; if (told.insert(w).second) LOGI("Police radio: no recording %s", w.c_str()); break; }
    if (all) for (auto& w : words) { Sample t; if (!AudioMixer::loadOne(t, w)) continue; std::vector<float> x; const double inc = t.rate / RATE; for (double at = 0; at < t.frames - 1; at += inc) { float a, b; AudioMixer::read(t, at, false, a, b); x.push_back((a + b) * 0.5f * vol); } in.push_back(std::move(x)); }
    const auto out = RadioChain::message(in, RATE); auto s = std::make_shared<Sample>(); s->rate = RATE; s->frames = (int)out.size(); s->pcm.reserve(out.size()); for (float x : out) s->pcm.push_back((int16_t)(x * 32000.f));
    std::lock_guard<std::mutex> g(mixer->lock); mixer->call = s; mixer->callAt = 0; return all ? out.size() / RATE : 0.f;
}
Barrier Spatial::ask(vec3 p) const { return wallTo && *wallTo ? (*wallTo)(p) : WALL_NONE; }
bool Audio::spatialOn() const { return spatial != nullptr; }
const char* Audio::hrtfStatus() const { return spatial ? spatial->status() : "needs OpenAL"; }
void Audio::setHrtf(int mode) { if (spatial) spatial->reset(mode); }
void Audio::testSpeakers() { if (spatial) spatial->chime(); else for (float p : {-1.f, 1.f}) playUI(Sfx::Chime, 1, 1, p); }
const char* Audio::testing() const { return spatial ? spatial->said() : nullptr; }

// ---- offline renders for checking the mix without a sound card
int Audio::soundTest(const char* outDir) {
    std::filesystem::create_directories(outDir);
    constexpr int SR = 48000, STEP = SR / 60;
    AudioMixer m;
    m.start(SR); m.load();
    double cpu = 0, total = 0;
    auto run = [&](const char* name, float secs, auto&& fn) {
        std::vector<float> buf((size_t)(secs * 60) * STEP * 2);
        double t0 = nowMs();
        for (int f = 0; f < (int)(secs * 60); f++) {
            fn(f / 60.f, f);
            m.mix(buf.data() + (size_t)f * STEP * 2, STEP);
        }
        cpu += nowMs() - t0; total += secs * 1000;
        std::vector<int16_t> pcm(buf.size());
        for (size_t i = 0; i < buf.size(); i++) pcm[i] = (int16_t)(clampf(buf[i], -1.f, 1.f) * 32767.f);
        if (FILE* fp = std::fopen((std::string(outDir) + "/" + name + ".wav").c_str(), "wb")) {
            uint32_t bytes = (uint32_t)pcm.size() * 2, h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 1 | (2 << 16), (uint32_t)SR, (uint32_t)SR * 4, 4 | (16 << 16), 0x61746164, bytes};
            std::fwrite(h, 4, 11, fp); std::fwrite(pcm.data(), 2, pcm.size(), fp); std::fclose(fp);
        }
        // quiet gap so the next scene starts clean
        m.next = AudioScene{};
        std::vector<float> gap(SR * 4 * 2);
        m.mix(gap.data(), SR * 4);
    };
    auto fire = [&](Sfx s, vec3 p, float v = 1.f) { m.queue.push_back({s, p, v, 1.f, 0.f, false}); };
    for (int e = 0; e < (int)EngineKind::COUNT; e++) {
        float rpm = ENGINE_VOICES[e].idle, v = 0, shift = 0; int gear = 0;
        const float ratio[] = {130, 78, 54, 41, 33};
        const EngineVoice& ev = ENGINE_VOICES[e]; const float red = ev.redline * 0.98f;
        run((std::string("engine_") + ENGINE_NAMES[e]).c_str(), 14, [&](float t, int) {
            AudioScene s; CarSound& c = s.cars[0];
            c.key = 100 + e; c.pos = vec3(0, 0, 5); c.kind = (EngineKind)e;
            c.load = t < 2 ? 0.f : t < 10 ? 1.f : 0.f;
            v = std::max(0.f, v + (t < 2 ? 0.f : t < 10 ? 5.5f - v * 0.09f : -3.f) / 60.f);
            float want = std::max(ev.idle, v * ratio[gear] * red / 1500.f);
            if (want > red * 0.93f && gear < 4) { gear++; shift = 0.16f; }
            if ((shift -= 1 / 60.f) > 0) c.load = 0.1f;
            if (t > 10 && want < red * 0.35f && gear > 0) gear--;
            rpm += (want - rpm) * 0.25f;
            c.rpm = rpm; c.speed = v; s.airSpeed = v;
            m.next = s;
        });
    }
    run("skid", 6, [&](float t, int) {
        AudioScene s; CarSound& c = s.cars[0];
        c.key = 200; c.pos = vec3(0, 0, 5); c.rpm = 3000; c.load = 0.3f; c.speed = 18;
        c.brake = 0; c.slip = t < 1 ? 0 : t < 3 ? saturate((t - 1) * 1.6f) : t < 3.5f ? 0 : 0.6f; c.wet = 0; c.offRoad = t > 5;
        m.next = s;
    });
    run("brake", 7, [&](float t, int) { // a stop from 60 mph, a gentle one, then a handbrake slide
        AudioScene s; CarSound& c = s.cars[0];
        c.key = 201; c.pos = vec3(0, 0, 4); c.rpm = 1500; c.load = 0; c.wet = 0;
        if (t < 2.3f) { c.brake = t > 0.4f && t < 2.2f ? 1.f : 0.f; c.speed = std::max(0.f, 27.f - std::max(0.f, t - 0.4f) * 15.f); }
        else if (t < 5) { c.brake = t < 4.6f ? 0.45f : 0.f; c.speed = std::max(0.f, 15.f - (t - 2.3f) * 6.5f); }
        else { c.speed = 16.f - (t - 5) * 7.f; c.slip = t < 6.6f ? 0.8f : 0.f; }
        m.next = s;
    });
    run("guns_street", 14, [&](float t, int f) {
        AudioScene s; s.enclosure = 0.9f; s.roomSize = 14; m.next = s;
        const Sfx g[] = {Sfx::Pistol, Sfx::Smg, Sfx::Shotgun, Sfx::Rifle};
        int k = (int)(t / 3.5f); float u = t - k * 3.5f;
        if (k < 4 && (g[k] == Sfx::Smg ? (u < 1.f && f % 5 == 0) : (std::fabs(u - 0.2f) < 0.008f || std::fabs(u - 1.f) < 0.008f))) fire(g[k], vec3(0.3f, 0, 1));
    });
    run("guns_open_far", 8, [&](float, int f) { AudioScene s; m.next = s; if (f % 120 == 30) fire(Sfx::Rifle, vec3(20.f + f * 0.6f, 0, 0)); });
    run("crash_explosion", 8, [&](float, int f) {
        AudioScene s; s.enclosure = 0.6f; s.roomSize = 25; m.next = s;
        if (f == 20) fire(Sfx::Bump, vec3(0, 0, 4)); if (f == 90) { fire(Sfx::Crash, vec3(0, 0, 4)); fire(Sfx::Glass, vec3(0, 0, 4)); }
        if (f == 200) fire(Sfx::Explosion, vec3(20, 0, 10));
    });
    run("passby_siren", 10, [&](float t, int) {
        AudioScene s; s.enclosure = 0.7f; s.roomSize = 18; s.city = 1;
        CarSound& c = s.cars[1]; c.key = 300; c.kind = EngineKind::V8; c.vel = vec3(25, 0, 0); c.pos = vec3(-125 + t * 25, 0, 5); c.rpm = 3800; c.load = 0.8f; c.speed = 25;
        s.sirens[0] = {301, c.pos, c.vel, false};
        m.next = s;
    });
    run("ambience", 16, [&](float t, int f) {
        AudioScene s; s.city = t < 4 ? 1.f : 0; s.swamp = t > 4 && t < 8 ? 1.f : 0; s.rain = t > 8 && t < 12 ? 0.8f : 0; s.wind = t > 8 && t < 12 ? 0.8f : 0; s.heli = t > 12; s.heliPos = vec3(30, 40, 30);
        m.next = s;
        if (f == 60 * 9) fire(Sfx::ThunderNear, vec3(0));
    });
    run("thunder", 44, [&](float, int f) { AudioScene s; s.rain = 0.5f; s.wind = 0.4f; m.next = s; if (f == 60) fire(Sfx::ThunderNear, vec3(0)); if (f == 60 * 15) fire(Sfx::ThunderMid, vec3(0)); if (f == 60 * 29) fire(Sfx::ThunderFar, vec3(0)); });
    run("smash_scrape", 9, [&](float t, int f) {
        AudioScene s; s.enclosure = 0.5f; s.roomSize = 25; CarSound& c = s.cars[0]; c.key = 5; c.pos = vec3(0, 0, 4); c.rpm = 2500; c.load = 0.4f; c.speed = 15; c.scrape = t > 5 && t < 8 ? 0.8f : 0; m.next = s;
        if (f == 30) fire(Sfx::Smash, vec3(0, 0, 5)); if (f == 220) fire(Sfx::TyrePop, vec3(0, 0, 3));
    });
    run("feet_doors", 6, [&](float, int f) {
        m.next = AudioScene{};
        if (f < 150 && f % 30 == 0) fire(Sfx::Step, vec3(0, 0, 3)); if (f >= 150 && f < 240 && f % 22 == 0) fire(Sfx::StepSoft, vec3(0, 0, 3));
        if (f == 260) fire(Sfx::DoorOpen, vec3(0, 0, 3)); if (f == 300) fire(Sfx::DoorClose, vec3(0, 0, 3)); if (f == 330) fire(Sfx::Punch, vec3(0, 0, 3));
    });
    // ---- the same sounds put in their places by OpenAL, rendered without a device: what reaches each ear
    for (int mode : {0, 2}) {
        g_settings.hrtf = mode; AudioMixer mm; Spatial sp(mm); if (!sp.open(true)) { std::printf("OpenAL: not here\n"); return 1; } mm.load(); int bad = 0;
        auto rendered = [&](const char* name, float secs, auto&& fn) { const int frames = (int)(secs * 60); std::vector<float> b((size_t)frames * STEP * 2); for (int f = 0; f < frames; f++) { AudioScene s; fn(f / 60.f, f, s); { std::lock_guard<std::mutex> g(mm.lock); mm.next = s; } sp.update(s); sp.render(b.data() + (size_t)f * STEP * 2, STEP); SDL_Delay(1); }
            for (float x : b) bad += !std::isfinite(x); std::vector<int16_t> pcm(b.size()); for (size_t i = 0; i < b.size(); i++) pcm[i] = (int16_t)(clampf(b[i], -1.f, 1.f) * 32767.f);
            if (FILE* fp = std::fopen((std::string(outDir) + "/al_" + (mode ? "hrtf_" : "") + name + ".wav").c_str(), "wb")) { uint32_t bytes = (uint32_t)pcm.size() * 2, h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 1 | (2 << 16), (uint32_t)SR, (uint32_t)SR * 4, 4 | (16 << 16), 0x61746164, bytes}; std::fwrite(h, 4, 11, fp); std::fwrite(pcm.data(), 2, pcm.size(), fp); std::fclose(fp); } return b; };
        auto ears = [](const std::vector<float>& b, size_t from, size_t to) { double l = 0, r = 0; for (size_t i = from; i < to; i++) { l += b[i * 2] * b[i * 2]; r += b[i * 2 + 1] * b[i * 2 + 1]; } const double n = (double)(to - from); return std::pair{20 * std::log10(std::sqrt(l / n) + 1e-7), 20 * std::log10(std::sqrt(r / n) + 1e-7)}; };
        auto siren = [](AudioScene& s, vec3 p, vec3 v = vec3(0)) { s.forward = vec3(0, 0, -1); s.sirens[0] = {5, p, v, true}; };
        std::printf("%s\n", mode ? "HRTF on" : "HRTF off"); const struct { const char* n; vec3 p; } W[] = {{"left", {-15, 0, 0}}, {"right", {15, 0, 0}}, {"front", {0, 0, -15}}, {"behind", {0, 0, 15}}, {"above", {0, 15, 0}}};
        for (auto& w : W) { const auto b = rendered(w.n, 2.5f, [&](float, int, AudioScene& s) { siren(s, w.p); }); const auto [l, r] = ears(b, SR, SR * 2); std::printf("  siren %-7s L %6.1f R %6.1f dB\n", w.n, l, r); }
        for (float d : {10.f, 40.f, 160.f}) { const auto b = rendered(("far" + std::to_string((int)d)).c_str(), 2.5f, [&](float, int, AudioScene& s) { siren(s, vec3(0, 0, -d)); }); const auto [l, r] = ears(b, SR, SR * 2); std::printf("  siren at %3.0f m: %6.1f dB\n", d, (l + r) / 2); }
        for (float k : {0.f, 0.8f}) { const auto b = rendered(k > 0 ? "windows_up" : "windows_down", 2.5f, [&](float, int, AudioScene& s) { siren(s, vec3(0, 0, -15)); s.muffle = k; }); const auto [l, r] = ears(b, SR, SR * 2); std::printf("  siren, muffle %.1f: %6.1f dB\n", k, (l + r) / 2); }
        for (float k : {0.f, 1.f}) { const auto b = rendered(k > 0 ? "shot_tunnel" : "shot_open", 5.f, [&](float, int f, AudioScene& s) { s.forward = vec3(0, 0, -1); s.zone = k > 0 ? ZONE_TUNNEL : ZONE_OPEN; if (f == 150) sp.play(Sfx::Pistol, vec3(0, 0, -3), 1, 1); }); const auto [l, r] = ears(b, (size_t)(SR * 3.5f), SR * 4); std::printf("  pistol %s, one second later: %6.1f dB\n", k > 0 ? "in the tunnel" : "in the open", (l + r) / 2); }
        for (int k = 0; k < WALLS; k++) { const auto b = rendered((std::string("wall_") + (k ? WALL_NAMES[k] : "none")).c_str(), 2.5f, [&](float, int, AudioScene& s) { siren(s, vec3(0, 0, -15)); s.sirens[0].wall = (Barrier)k; }); const auto [l, r] = ears(b, SR, SR * 2); std::printf("  siren behind %-9s %6.1f dB\n", k ? WALL_NAMES[k] : "nothing", (l + r) / 2); }
        for (int k = 0; k < SURFACES; k++) { const auto b = rendered((std::string("ev_on_") + SURFACE_NAMES[k]).c_str(), 3.f, [&](float, int, AudioScene& s) { s.forward = vec3(0, 0, -1); CarSound& c = s.cars[0]; c.key = 77; c.pos = vec3(0, -1, -4.5f); c.speed = 18; c.motor = .3f; c.load = .3f; c.engineOn = true; c.rpm = 0; c.surface = (Surface)k; c.wet = k == SURF_WET ? .9f : 0.f; c.offRoad = k == SURF_GRAVEL || k == SURF_SAND; }); double lo = 0, hi = 0; float p = 0; for (size_t i = SR * 2; i < SR * 3; i++) { const float x = (b[i * 2] + b[i * 2 + 1]) * .5f; p += (x - p) * .2f; lo += p * p; hi += (x - p) * (x - p); } std::printf("  EV at 40 mph on %-11s low %6.1f dB, high %6.1f dB\n", SURFACE_NAMES[k], 10 * std::log10(lo / SR + 1e-12), 10 * std::log10(hi / SR + 1e-12)); }
        for (int in_ = 0; in_ < 2; in_++) { const auto b = rendered(in_ ? "ev_tunnel" : "ev_open", 5.f, [&](float, int, AudioScene& s) { s.forward = vec3(0, 0, -1); s.zone = in_ ? ZONE_TUNNEL : ZONE_OPEN; s.tunnel = (float)in_; s.enclosure = (float)in_; s.roomSize = in_ ? 34.f : 60.f; const float v = 36.f; s.airSpeed = v * (in_ ? .58f : 1.f); s.vel = vec3(0, 0, -v); CarSound& c = s.cars[0]; c.key = 77; c.pos = vec3(0, -1, -4.5f); c.vel = s.vel; c.speed = v; c.motor = .7f; c.load = .7f; });
            double tone = 0, all = 0; const size_t A = SR * 3, B = SR * 4; for (size_t i = A; i < B; i++) { const double x = (b[i * 2] + b[i * 2 + 1]) * .5; all += x * x; } for (int hz = 1000; hz < 1500; hz += 5) { double re = 0, im = 0; for (size_t i = A; i < B; i++) { const double x = (b[i * 2] + b[i * 2 + 1]) * .5, w = 6.283185307 * hz * i / SR; re += x * std::cos(w); im += x * std::sin(w); } tone = std::max(tone, 2 * (re * re + im * im) / double(B - A)); } // the strongest line of its motor against everything
            std::printf("  EV at 80 mph %-13s all %6.1f dB, motor %6.1f dB\n", in_ ? "in the tunnel" : "in the open", 10 * std::log10(all / (B - A) + 1e-12), 10 * std::log10(tone / (B - A) + 1e-12)); }
        for (int z = 0; z < ZONES; z++) { const auto b = rendered((std::string("zone_") + ZONE_NAMES[z]).c_str(), 4.f, [&](float, int f, AudioScene& s) { s.forward = vec3(0, 0, -1); s.zone = z; if (f == 90) sp.play(Sfx::Pistol, vec3(0, 0, -3), 1, 1); }); const auto [l, r] = ears(b, SR * 2, (size_t)(SR * 2.5f)); float top = 0; for (float x : b) top = std::max(top, std::fabs(x)); std::printf("  pistol, %-14s half a second later %6.1f dB, loudest %.2f\n", ZONE_NAMES[z], (l + r) / 2, top); }
        rendered("passby", 8.f, [&](float t, int, AudioScene& s) { siren(s, vec3(-120 + 30 * t, 0, -6), vec3(30, 0, 0)); CarSound& c = s.cars[1]; c.key = 9; c.kind = EngineKind::V8; c.pos = s.sirens[0].pos; c.vel = s.sirens[0].vel; c.rpm = 3800; c.load = .8f; c.speed = 30; });
        { std::error_code ec; const auto folder = std::filesystem::path(outDir) / "Radio"; std::filesystem::create_directories(folder, ec); const int N = SR * 20; std::vector<int16_t> tone((size_t)N * 2); for (int i = 0; i < N; i++) tone[i * 2] = tone[i * 2 + 1] = (int16_t)(9000 * std::sin(i * 0.0576f) + 6000 * std::sin(i * 0.31f));
          if (FILE* fp = std::fopen((folder / "tone.wav").string().c_str(), "wb")) { uint32_t bytes = N * 4, h[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 1 | (2 << 16), (uint32_t)SR, (uint32_t)SR * 4, 4 | (16 << 16), 0x61746164, bytes}; std::fwrite(h, 4, 11, fp); std::fwrite(tone.data(), 4, N, fp); std::fclose(fp); }
          mm.radio.start(folder, SR); mm.radio.enable(true); const auto b = rendered("radio", 9.f, [&](float t, int, AudioScene& s) { SDL_Delay(4); s.forward = vec3(0, 0, -1); if (t > 4.5f) { s.radioOut = 1; s.radioPos = vec3(-4, 0, 0); } });
          const auto [l, r] = ears(b, (size_t)(SR * 3.f), (size_t)(SR * 4.f)); const auto [l2, r2] = ears(b, SR * 7, SR * 8); std::printf("  radio in the car L %6.1f R %6.1f dB; out of it, car on the left L %6.1f R %6.1f dB\n", l, r, l2, r2); mm.radio.enable(false); }
        rendered("broken_numbers", 1.f, [&](float, int f, AudioScene& s) { const float nan = std::nanf(""); siren(s, vec3(nan, 0, 1), vec3(nan, 1e30f, 0)); s.forward = vec3(nan); s.vel = vec3(1e20f); s.enclosure = nan; s.cars[1].key = 3; s.cars[1].pos = vec3(nan); if (f == 5) sp.play(Sfx::Pistol, vec3(1, 0, 0), 1, 1); });
        std::printf("  broken samples: %d, library error: %x\n", bad, sp.error());
    }
    { Sample t[3]; std::vector<std::vector<float>> in; for (int i = 0; i < 3; i++) { static const char* N[] = {"door_close", "honk", "punch_1"}; AudioMixer::loadOne(t[i], N[i]); std::vector<float> x; for (double at = 0; at < t[i].frames - 1; at += t[i].rate / 24000.0) { float a, b; AudioMixer::read(t[i], at, false, a, b); x.push_back((a + b) * .5f); } in.push_back(x); }
      const auto o = RadioChain::message(in, 24000); double e = 0; for (float x : o) e += x * x; std::printf("radio chain: %zu words, %.2f s, %.1f dB\n", in.size(), o.size() / 24000.0, 10 * std::log10(e / o.size() + 1e-12)); }
    std::printf("mixing took %.2f%% of real time\n", cpu / total * 100);
    return 0;
}
