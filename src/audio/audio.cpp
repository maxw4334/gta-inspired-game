#include "audio/audio.h"
#include "miniaudio.h"

static Audio* g_audio = nullptr;

void Audio::callback(void* dev, void* out, const void*, unsigned frames) {
    auto* d = (ma_device*)dev;
    auto* self = (Audio*)d->pUserData;
    self->mix((float*)out, frames);
}

bool Audio::init() {
    auto* dev = new ma_device;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 48000;
    cfg.dataCallback = [](ma_device* d, void* o, const void* i, ma_uint32 n) { Audio::callback(d, o, i, n); };
    cfg.pUserData = this;
    cfg.performanceProfile = ma_performance_profile_low_latency;
    if (ma_device_init(nullptr, &cfg, dev) != MA_SUCCESS) { LOGE("Audio device init failed"); delete dev; return false; }
    sampleRate = (float)dev->sampleRate;
    if (ma_device_start(dev) != MA_SUCCESS) { ma_device_uninit(dev); delete dev; return false; }
    device = dev;
    g_audio = this;
    LOGI("Audio: %u Hz", dev->sampleRate);
    return true;
}

void Audio::shutdown() {
    if (!device) return;
    auto* d = (ma_device*)device;
    ma_device_uninit(d);
    delete d;
    device = nullptr;
}

void Audio::pause(bool p) {
    if (!device) return;
    if (p) ma_device_stop((ma_device*)device); else ma_device_start((ma_device*)device);
}

void Audio::mix(float* out, unsigned frames) {
    float dt = 1.f / sampleRate;
    float tRpm = params.engineRpm.load(), tLoad = params.engineLoad.load(), tSlip = params.tyreSlip.load();
    float tSpeed = params.speed.load(), surf = params.surf.load(), city = params.city.load(), master = params.master.load();
    bool horn = params.horn.load();
    float imp = params.impact.exchange(0.f);
    if (imp > 0) impactEnv = std::max(impactEnv, std::min(1.f, imp));
    int fs = params.footstep.load();
    if (fs != lastFootstep) { lastFootstep = fs; stepEnv = 1.f; }
    float tRain = params.rain.load(), tWind = params.wind.load(), muffle = params.muffle.load();
    float th = params.thunder.exchange(0.f);
    if (th > 0) {
        // take the quietest slot
        int k = 0;
        for (int j = 1; j < 4; j++) if (rumbles[j].env < rumbles[k].env) k = j;
        bool close = params.thunderClose.load();
        rumbles[k] = {1.f, 0, 0, close ? 1.f : 0.f, 0, std::min(th, 1.f)};
    }

    uint32_t seq = params.shotSeq.load();
    if (seq != lastShotSeq) {
        lastShotSeq = seq;
        int k = 0;
        for (int j = 1; j < 6; j++) if (shots[j].t > shots[k].t) k = j;
        shots[k] = Shot{0.f, std::min(params.shotVol.load(), 1.5f), 0, 0, 0, params.shotKind.load()};
    }
    float ex = params.explosion.exchange(0.f);
    if (ex > 0) {
        int k = 0;
        for (int j = 1; j < 4; j++) if (rumbles[j].env < rumbles[k].env) k = j;
        rumbles[k] = {1.f, 0, 0, 1.f, 0, std::min(ex, 1.f) * 1.6f};
        impactEnv = std::max(impactEnv, std::min(1.f, ex));
    }
    float tSiren = params.siren.load(), tYelp = params.sirenYelp.load(), tHeli = params.heli.load();
    int cs = params.cash.load();
    if (cs != lastCash) { lastCash = cs; cashT = 0; }

    for (unsigned i = 0; i < frames; i++) {
        float k = 1.f - std::exp(-dt * 8.f);
        rpmSmooth += (tRpm - rpmSmooth) * k;
        loadSmooth += (tLoad - loadSmooth) * k;
        slipSmooth += (tSlip - slipSmooth) * (1.f - std::exp(-dt * 12.f));
        speedSmooth += (tSpeed - speedSmooth) * (1.f - std::exp(-dt * 3.f));
        float l = 0, r = 0;

        // Engine: firing frequency of a V8-ish (rpm/60 * 4) with sub-harmonics and grit.
        if (rpmSmooth > 100.f) {
            float f = rpmSmooth / 60.f * 4.f * 0.5f;
            enginePhase += f * dt;
            if (enginePhase > 1e6) enginePhase -= 1e6;
            double ph = enginePhase - std::floor(enginePhase);
            float saw = (float)(ph * 2.0 - 1.0);
            float sub = std::sin((float)(enginePhase * 0.5 * 2 * PI));
            float pulse = ph < 0.3 ? 1.f : -0.4f;
            float grit = noise() * (0.15f + loadSmooth * 0.35f);
            float raw = saw * 0.35f + sub * 0.4f + pulse * 0.25f * (0.5f + loadSmooth) + grit * 0.4f;
            // low-pass that opens with load
            float cut = 0.04f + loadSmooth * 0.12f + rpmSmooth / 9000.f * 0.15f;
            lp1 += (raw - lp1) * cut;
            lp2 += (lp1 - lp2) * cut;
            float vol = 0.22f + loadSmooth * 0.25f;
            l += lp2 * vol; r += lp2 * vol;
        }
        // Tyre squeal: band-limited noise around ~900 Hz with wobble
        if (slipSmooth > 0.15f) {
            squealPhase += (850.f + 120.f * std::sin((float)time * 13.f)) * dt;
            float sq = std::sin(squealPhase * 2 * PI) * 0.6f + noise() * 0.25f;
            float v = saturate((slipSmooth - 0.15f) * 1.5f) * 0.12f;
            l += sq * v; r += sq * v;
        }
        // Wind rises with speed
        windLp += (noise() - windLp) * (0.02f + saturate(speedSmooth / 60.f) * 0.1f);
        float wind = windLp * saturate(speedSmooth / 45.f) * 0.5f;
        l += wind; r += wind * 0.9f;
        // Surf: slow swelling filtered noise
        float swell = 0.55f + 0.45f * std::sin((float)time * 0.6f) * std::sin((float)time * 0.23f + 1.f);
        surfLp += (noise() - surfLp) * 0.06f;
        surfLp2 += (surfLp - surfLp2) * 0.15f;
        float sv = surf * swell * 0.35f;
        l += surfLp2 * sv; r += surfLp * sv * 0.8f;
        // City bed: very low rumble
        cityLp += (noise() - cityLp) * 0.008f;
        l += cityLp * city * 0.25f; r += cityLp * city * 0.25f;
        // Horn: two detuned square-ish tones
        if (horn) {
            hornPhase1 += 415.f * dt; hornPhase2 += 523.f * dt;
            float h = (std::fmod((float)hornPhase1, 1.f) < 0.5f ? 1.f : -1.f) * 0.5f + (std::fmod((float)hornPhase2, 1.f) < 0.5f ? 1.f : -1.f) * 0.5f;
            l += h * 0.08f; r += h * 0.08f;
        }
        // Impact thump
        if (impactEnv > 0.001f) {
            impactLp += (noise() - impactLp) * 0.05f;
            float th = (impactLp * 2.f + std::sin((float)time * 2 * PI * 55.f) * 0.5f) * impactEnv * 0.6f;
            l += th; r += th;
            impactEnv *= 1.f - dt * 9.f;
        }
        // Footstep tick
        if (stepEnv > 0.001f) {
            stepLp += (noise() - stepLp) * 0.3f;
            float st = stepLp * stepEnv * 0.15f;
            l += st; r += st;
            stepEnv *= 1.f - dt * 40.f;
        }
        // Weather: rain hiss (high-passed noise) with random drop ticks, gusty wind, rolling thunder.
        rainSmooth += (tRain - rainSmooth) * (1.f - std::exp(-dt * 1.5f));
        windSmooth += (tWind - windSmooth) * (1.f - std::exp(-dt * 1.0f));
        float dull = 1.f - muffle * 0.6f;
        if (rainSmooth > 0.005f) {
            float nz = noise();
            rainLp += (nz - rainLp) * (0.35f - muffle * 0.25f);
            rainHp += (rainLp - rainHp) * 0.03f;   // band-pass: drop the rumble, keep the hiss
            float hiss = (rainLp - rainHp) * 1.6f;
            if (noise() > 1.f - 0.0006f * rainSmooth * (1 + muffle * 3)) dropEnv = 1.f; // drops on the roof when in a car
            dropLp += (noise() - dropLp) * 0.5f;
            float drop = dropLp * dropEnv;
            dropEnv *= 1.f - dt * 60.f;
            float rv = rainSmooth * 0.22f * dull;
            l += hiss * rv + drop * rainSmooth * 0.15f; r += (hiss * 0.9f + noise() * 0.05f) * rv + drop * rainSmooth * 0.12f;
        }
        if (windSmooth > 0.02f) {
            gustLp += (noise() - gustLp) * 0.00004f; // very slow random gusting
            weatherWindLp += (noise() - weatherWindLp) * (0.012f + windSmooth * 0.03f);
            weatherWindLp2 += (weatherWindLp - weatherWindLp2) * 0.2f;
            float g = saturate(0.6f + gustLp * 40.f);
            float wv = windSmooth * windSmooth * 0.9f * g * dull;
            l += weatherWindLp2 * wv; r += weatherWindLp * wv * 0.85f;
        }
        for (auto& rb : rumbles) {
            if (rb.env < 0.0005f) continue;
            rb.t += dt;
            // crack: a sharp broadband snap for close strikes, then the low roll
            float crack = rb.crack > 0 && rb.t < 0.25f ? noise() * std::exp(-rb.t * 18.f) * 0.9f : 0.f;
            rb.lp += (noise() - rb.lp) * 0.02f;
            rb.lp2 += (rb.lp - rb.lp2) * 0.08f;
            float roll = 0.65f + 0.35f * std::sin(rb.t * 5.3f + std::sin(rb.t * 1.7f) * 3.f);
            float attack = saturate(rb.t / (rb.crack > 0 ? 0.03f : 0.6f));
            float v = (rb.lp2 * 5.f * roll * attack + crack) * rb.env * rb.gain * (1.f - muffle * 0.4f);
            l += v; r += v * 0.95f;
            rb.env *= 1.f - dt * (rb.t < 1.5f ? 0.35f : 0.9f);
        }
        // Gunshots: a broadband crack, a low body thump and a short filtered tail (street echo)
        for (auto& sh : shots) {
            if (sh.t > 1.5f) continue;
            float t = sh.t;
            float n = noise();
            float crackDecay = 70.f, bodyHz = 110.f, bodyDecay = 30.f, tail = 7.f, crackGain = 0.9f, bodyGain = 0.6f;
            switch (sh.kind) {
            case 0: crackDecay = 200.f; crackGain = 0.15f; bodyHz = 70.f; bodyDecay = 25.f; bodyGain = 0.7f; tail = 30.f; break; // punch
            case 2: crackDecay = 90.f; crackGain = 0.7f; bodyHz = 140.f; bodyGain = 0.4f; tail = 10.f; break;
            case 3: crackDecay = 40.f; crackGain = 1.0f; bodyHz = 70.f; bodyDecay = 14.f; bodyGain = 1.0f; tail = 4.f; break;
            case 4: crackDecay = 80.f; crackGain = 1.0f; bodyHz = 95.f; bodyGain = 0.6f; tail = 5.f; break;
            case 5: crackDecay = 400.f; crackGain = 0.25f; bodyGain = 0.f; tail = 200.f; break; // dry click
            default: break;
            }
            sh.hp += (n - sh.hp) * 0.6f;
            float crack = (n - sh.hp) * std::exp(-t * crackDecay) * crackGain;
            float body = std::sin(t * 2 * PI * bodyHz * (1.f - t * 2.f)) * std::exp(-t * bodyDecay) * bodyGain;
            sh.lp += (n - sh.lp) * 0.08f;
            sh.lp2 += (sh.lp - sh.lp2) * 0.15f;
            float echo = sh.lp2 * std::exp(-t * tail) * (t > 0.02f ? 1.2f : 0.f);
            float v = (crack + body + echo) * sh.gain * 0.8f * (1.f - muffle * 0.3f);
            l += v; r += v * 0.97f;
            sh.t += dt;
        }
        // Cash pickup: two quick bright tones
        if (cashT < 0.3f) {
            float f = cashT < 0.08f ? 1318.f : 1760.f;
            float v = std::sin(cashT * 2 * PI * f) * std::exp(-(cashT < 0.08f ? cashT : cashT - 0.08f) * 18.f) * 0.12f;
            l += v; r += v;
            cashT += dt;
        }
        // Police siren: a two-tone-ish electronic wail (slow sweep) that switches to a fast yelp up close.
        sirenSmooth += (tSiren - sirenSmooth) * (1.f - std::exp(-dt * 4.f));
        yelpSmooth += (tYelp - yelpSmooth) * (1.f - std::exp(-dt * 2.f));
        if (sirenSmooth > 0.002f) {
            float rate = 1.f / 4.2f + yelpSmooth * (1.f / 0.32f - 1.f / 4.2f);
            sirenLfo += rate * dt;
            if (sirenLfo > 1.0) sirenLfo -= 1.0;
            float tri = (float)(sirenLfo < 0.5 ? sirenLfo * 2.0 : 2.0 - sirenLfo * 2.0); // 0..1..0
            float f = 650.f + 750.f * tri;
            sirenPhase += f * dt;
            if (sirenPhase > 1e6) sirenPhase -= 1e6;
            float ph = (float)(sirenPhase - std::floor(sirenPhase));
            float raw = std::tanh(std::sin(ph * 2 * PI) * 2.5f) + 0.25f * std::sin(ph * 4 * PI);
            sirenLp += (raw - sirenLp) * (0.35f - muffle * 0.2f);
            float v = sirenLp * sirenSmooth * 0.22f;
            l += v; r += v;
        }
        // Helicopter: blade slap (noise bursts at ~11 Hz) over a low turbine drone
        heliSmooth += (tHeli - heliSmooth) * (1.f - std::exp(-dt * 2.f));
        if (heliSmooth > 0.002f) {
            heliPhase += 10.8 * dt;
            if (heliPhase > 1e6) heliPhase -= 1e6;
            float ph = (float)(heliPhase - std::floor(heliPhase));
            float slap = std::exp(-ph * 9.f);
            heliLp += (noise() - heliLp) * 0.08f;
            heliLp2 += (heliLp - heliLp2) * 0.15f;
            float drone = std::sin((float)time * 2 * PI * 46.f) * 0.3f + std::sin((float)time * 2 * PI * 92.f) * 0.12f;
            float v = (heliLp2 * slap * 3.2f + drone * (0.3f + 0.4f * slap)) * heliSmooth * 0.5f;
            l += v; r += v;
        }
        time += dt;
        out[i * 2] = std::tanh(l * master);
        out[i * 2 + 1] = std::tanh(r * master);
    }
}
