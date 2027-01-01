// Included by audio.cpp. The sounds the game makes, put in their places by OpenAL Soft: where they come from, how far, how fast they
// pass, what the walls send back. What is modelled live (engines, sirens, planes) is pulled out of the mixer by callbacks; recordings
// are buffers. Whatever surrounds the listener (rain, wind, the town, the radio) is one plain stereo source that no filter colors.
// The library is opened while the game runs and is a file of its own, as its license (LGPL 2.1) asks. Without it the mixer plays alone.
#define AL_NO_PROTOTYPES
#define ALC_NO_PROTOTYPES
#include "AL/al.h"
#include "AL/alc.h"
#include "AL/alext.h"
#include "AL/efx.h"

class Spatial {
    template<class F> bool get(F& f, const char* name) { f = (F)(void*)SDL_LoadFunction(lib, name); return f != nullptr; }
    template<class F> void ext(F& f, const char* name) { f = (F)alGetProcAddress(name); }
    SDL_SharedObject* lib = nullptr; AudioMixer& m; ALCdevice* dev = nullptr; ALCcontext* ctx = nullptr;
    LPALCOPENDEVICE alcOpenDevice = nullptr; LPALCCLOSEDEVICE alcCloseDevice = nullptr; LPALCCREATECONTEXT alcCreateContext = nullptr; LPALCDESTROYCONTEXT alcDestroyContext = nullptr;
    LPALCMAKECONTEXTCURRENT alcMakeContextCurrent = nullptr; LPALCGETINTEGERV alcGetIntegerv = nullptr; LPALCGETPROCADDRESS alcGetProcAddress = nullptr; LPALCISEXTENSIONPRESENT alcIsExtensionPresent = nullptr;
    LPALCSUSPENDCONTEXT alcSuspendContext = nullptr; LPALCPROCESSCONTEXT alcProcessContext = nullptr; LPALGETPROCADDRESS alGetProcAddress = nullptr;
    LPALGENSOURCES alGenSources = nullptr; LPALDELETESOURCES alDeleteSources = nullptr; LPALSOURCEF alSourcef = nullptr; LPALSOURCE3F alSource3f = nullptr; LPALSOURCEI alSourcei = nullptr; LPALSOURCE3I alSource3i = nullptr;
    LPALGETSOURCEI alGetSourcei = nullptr; LPALSOURCEPLAY alSourcePlay = nullptr; LPALSOURCESTOP alSourceStop = nullptr; LPALSOURCEPAUSE alSourcePause = nullptr;
    LPALGENBUFFERS alGenBuffers = nullptr; LPALDELETEBUFFERS alDeleteBuffers = nullptr; LPALBUFFERDATA alBufferData = nullptr; LPALLISTENERF alListenerf = nullptr; LPALLISTENER3F alListener3f = nullptr; LPALLISTENERFV alListenerfv = nullptr;
    LPALSPEEDOFSOUND alSpeedOfSound = nullptr; LPALDOPPLERFACTOR alDopplerFactor = nullptr; LPALDISTANCEMODEL alDistanceModel = nullptr; LPALGETERROR alGetError = nullptr; LPALGETSTRING alGetString = nullptr;
    LPALBUFFERCALLBACKSOFT alBufferCallback = nullptr; LPALCRESETDEVICESOFT alcReset = nullptr; LPALCDEVICEPAUSESOFT alcPause = nullptr; LPALCDEVICERESUMESOFT alcResume = nullptr; LPALCREOPENDEVICESOFT alcReopen = nullptr;
    LPALCLOOPBACKOPENDEVICESOFT alcLoopback = nullptr; LPALCRENDERSAMPLESSOFT alcRender = nullptr;
    LPALGENEFFECTS alGenEffects = nullptr; LPALEFFECTI alEffecti = nullptr; LPALEFFECTF alEffectf = nullptr; LPALGENFILTERS alGenFilters = nullptr; LPALFILTERI alFilteri = nullptr; LPALFILTERF alFilterf = nullptr;
    LPALGENAUXILIARYEFFECTSLOTS alGenSlots = nullptr; LPALAUXILIARYEFFECTSLOTI alSloti = nullptr; LPALAUXILIARYEFFECTSLOTF alSlotf = nullptr;

    // ---- the live ones
    enum Kind { BED, CAR, SIREN = CAR + AUDIO_CARS, PLANE = SIREN + AUDIO_SIRENS, HELI, DOOR, LIVE };
    struct Live { Spatial* me = nullptr; int id = 0; ALuint src = 0, buf = 0; } live[LIVE];
    static constexpr int SHOTS = 44; struct Shot { ALuint src = 0; float worth = 0; vec3 pos{0}; bool vehicle = false; float gain = 1; } shots[SHOTS];
    struct Wait { Sfx s; vec3 pos; float vol, pitch, left; }; std::vector<Wait> waiting;
    ALuint bufs[(int)Sfx::COUNT][6]{}, slot = 0, effect = 0, tone = 0, sendTone = 0, bell = 0; bool efx = false, paused = false; int testAt = -1; double testNext = 0, lastSeen = 0; Rng rng{77}; vec3 ear{0};
    struct Room { float density, diffusion, gain, hf, decay, hfRatio, early, earlyDelay, late, lateDelay, echo; } room{1, 1, 0, .8f, 1, .8f, .2f, .02f, .5f, .03f, 0};
    static constexpr float LOUD = 1.55f, HEAD = 0.5f; // a source may not be louder than 1: everything goes in at half and the listener makes up for it
    static vec3 safe(vec3 v, float top = 1e5f) { for (int i = 0; i < 3; i++) v[i] = std::isfinite(v[i]) ? clampf(v[i], -top, top) : 0.f; return v; }
    static float ok(float x, float lo, float hi, float otherwise) { return std::isfinite(x) ? clampf(x, lo, hi) : otherwise; }

    void sync() { if (std::unique_lock<std::mutex> g(m.lock, std::try_to_lock); g.owns_lock()) { m.sc = m.next; m.levels = m.targetLevels; } }
    static ALsizei AL_APIENTRY pull(ALvoid* user, ALvoid* data, ALsizei bytes) AL_API_NOEXCEPT17 { Live& l = *(Live*)user; l.me->fill(l.id, (float*)data, bytes / (l.id == BED ? 8 : 4)); return bytes; }
    void fill(int id, float* out, int n) { // on the library's thread, one source after the other
        if (id == BED) { m.mix(out, n); for (int i = 0; i < n * 2; i++) out[i] = std::isfinite(out[i]) ? out[i] * HEAD : 0.f; return; }
        sync(); const float cars = AudioLevels::gain(m.levels.cars), fx = AudioLevels::gain(m.levels.sfx);
        if (id == DOOR) { // what the radio has just played, from the car. Kept a little behind the bed, and brought back when it strays
            const unsigned have = m.doorAt - m.doorRead; if (have > 6000 || have < (unsigned)n) m.doorRead = m.doorAt - std::min(m.doorAt, std::max<unsigned>(n, 2048));
            for (int i = 0; i < n; i++) out[i] = m.doorRead != m.doorAt ? m.door[m.doorRead++ % AudioMixer::DOOR] * LOUD * 1.6f : 0.f; return; }
        while (n > 0) { const int k = std::min(n, 64); const float bt = k / m.sr;
            if (id < SIREN) { auto& s = m.cars[id - CAR]; m.carControl(id - CAR, bt); for (int i = 0; i < k; i++) out[i] = s.fade > 0 ? m.carRaw(s) * cars * LOUD : 0.f; }
            else if (id < PLANE) { auto& s = m.sirens[id - SIREN]; m.sirenControl(id - SIREN, bt); for (int i = 0; i < k; i++) out[i] = s.fade > 0 ? m.sirenRaw(s) * fx * LOUD : 0.f; }
            else if (id == PLANE) { m.planeControl(bt); for (int i = 0; i < k; i++) out[i] = m.planeFade > 0.003f ? m.planeRaw() * fx * LOUD : 0.f; }
            else { m.heliControl(bt); for (int i = 0; i < k; i++) { float a = 0, b = 0; if (m.heliFade > 0.003f) m.loopInto(LOOP_HELI, 0.8f, 0.9f, 1.0, a, b); out[i] = (a + b) * 0.5f * m.heliFade * fx * LOUD; } }
            for (int i = 0; i < k; i++) out[i] = std::isfinite(out[i]) ? clampf(out[i], -4.f, 4.f) : 0.f;
            out += k; n -= k; }
    }
    void at(ALuint s, vec3 p, vec3 v) { p = safe(p); v = safe(v, 90.f); if (const float l = glm::length(v); l > 90.f) v *= 90.f / l; alSource3f(s, AL_POSITION, p.x, p.y, p.z); alSource3f(s, AL_VELOCITY, v.x, v.y, v.z); } // never faster than a quarter of sound: pitch stays between 0.74 and 1.36
    void nature(ALuint s, float ref, float send, float air) { // how it fades, how much the walls get, how soon the highs are lost
        alSourcef(s, AL_REFERENCE_DISTANCE, ref); alSourcef(s, AL_ROLLOFF_FACTOR, 1.f); alSourcef(s, AL_MAX_DISTANCE, 4000.f);
        if (!efx) return; alSourcef(s, AL_AIR_ABSORPTION_FACTOR, air); alSourcef(s, AL_ROOM_ROLLOFF_FACTOR, 0.25f);
        alFilterf(sendTone, AL_LOWPASS_GAIN, ok(send, 0, 1, 0)); alFilterf(sendTone, AL_LOWPASS_GAINHF, 0.85f); alSource3i(s, AL_AUXILIARY_SEND_FILTER, slot, 0, sendTone);
    }
    // What is heard through walls and through the car one sits in (shut 0..1): the direct way by what they let by, the echo by half as much,
    // for that comes in from everywhere. kept: eased, so that nothing jumps when somebody drives past a corner.
    struct Through { vec2 is{1, 1}; }; Through liveWall[LIVE];
    void muffled(ALuint s, Barrier wall, float shut, float send, Through* kept = nullptr, float dt = 0) {
        if (!efx) return; const auto& M = AudioMaterials::get(); vec2 g = M.through[wall] * glm::mix(vec2(1), M.through[WALL_CAR], saturate(shut / 0.8f)); if (kept) { kept->is += (g - kept->is) * (1.f - std::exp(-dt * 3.f / M.fade)); g = kept->is; }
        alFilterf(tone, AL_LOWPASS_GAIN, ok(g.x, 0, 1, 1)); alFilterf(tone, AL_LOWPASS_GAINHF, ok(g.y, 0, 1, 1)); alSourcei(s, AL_DIRECT_FILTER, tone);
        alFilterf(sendTone, AL_LOWPASS_GAIN, ok(send * lerpf(1.f, g.x, 0.5f), 0, 1, 0)); alFilterf(sendTone, AL_LOWPASS_GAINHF, ok(lerpf(0.85f, 0.14f, kept ? shutIn : 0.f) * lerpf(1.f, g.y, 0.6f), 0, 1, 0)); alSource3i(s, AL_AUXILIARY_SEND_FILTER, slot, 0, sendTone); }

    static constexpr float loudIn = 0.55f; /* between walls a shot and its first echoes come on top of each other: room for both, or the limiter would press down everything else */ Room zones[ZONES]; float crossfade = 0.32f, shutIn = 0;
    void loadZones() { // GPT's table: seconds, milliseconds, and shares from 0 to 1. What it does not say (how dense, how much comes first) is here
        static const Room SHAPE[ZONES] = {{1.f, .30f, 0, .35f, 0, 0, .10f, 0, .16f, .010f, .25f}, {1.f, .85f, 0, .42f, 0, 0, .34f, 0, .85f, .025f, .10f}, {1.f, .85f, 0, .50f, 0, 0, .55f, 0, .75f, .020f, .08f}, {.6f, 1.f, 0, .45f, 0, 0, .60f, 0, .80f, .008f, 0}, {.5f, .9f, 0, .88f, 0, 0, .90f, 0, 1.00f, .008f, .05f}, {.9f, 1.f, 0, .72f, 0, 0, .60f, 0, 1.20f, .015f, 0}, {1.f, .9f, 0, .45f, 0, 0, .45f, 0, .85f, .030f, .12f}};
        static const float TABLE[ZONES][4] = {{.25f, .015f, 5, .75f}, {2.7f, .48f, 33, .72f}, {.94f, .22f, 18, .76f}, {.62f, .16f, 9, .48f}, {1.15f, .29f, 11, .85f}, {1.75f, .32f, 17, .74f}, {3.3f, .46f, 49, .66f}}; // as it was, should the file be broken
        nlohmann::json j; std::string text; try { if (loadGameFile("data/acoustics.json", text)) j = nlohmann::json::parse(text); } catch (const std::exception& e) { LOGE("data/acoustics.json: %s", e.what()); }
        for (int i = 0; i < ZONES; i++) { Room& r = zones[i] = SHAPE[i]; float v[4] = {TABLE[i][0], TABLE[i][1], TABLE[i][2], TABLE[i][3]}; static const char* K[4] = {"decay_s", "wet", "pre_delay_ms", "hf_ratio"}; try { if (j.contains("zones") && j["zones"].contains(ZONE_NAMES[i])) for (int k = 0; k < 4; k++) v[k] = j["zones"][ZONE_NAMES[i]].value(K[k], v[k]); } catch (...) {}
            r.decay = ok(v[0], .1f, 20, 1); r.gain = ok(v[1], 0, 1, .1f); r.earlyDelay = ok(v[2] * .001f, 0, .3f, .01f); r.hfRatio = ok(v[3], .1f, 2, .7f); }
        try { crossfade = ok(j.value("zone_crossfade_s", crossfade), .02f, 5, .32f); } catch (...) {}
    }
    void rooms(const AudioScene& s, float dt) {
        static const Room STREET = {1.f, .65f, .20f, .60f, 1.3f, .65f, .35f, .035f, .55f, .030f, .20f}, ALLEY = {1.f, .80f, .26f, .75f, 1.1f, .75f, .70f, .012f, .90f, .014f, .12f}; // between houses: how much depends on the walls the rays find
        auto mixed = [](const Room& a, const Room& b, float k) { Room r; for (int i = 0; i < 11; i++) ((float*)&r)[i] = lerpf(((const float*)&a)[i], ((const float*)&b)[i], k); return r; };
        const int z = s.zone >= 0 && s.zone < ZONES ? s.zone : 0; Room want = zones[z];
        if (z == ZONE_OPEN) { const float walls = ok(s.enclosure, 0, 1, 0), tight = saturate((30.f - ok(s.roomSize, 1, 200, 40)) / 24.f); want = mixed(want, mixed(STREET, ALLEY, tight), walls); want = mixed(want, zones[ZONE_OVERPASS], ok(s.overhead, 0, 1, 0) * 0.8f); }
        room = mixed(room, want, 1.f - std::exp(-dt * 3.f / crossfade)); static int turn = 0; if (++turn % 6) return; // ten times a second is plenty
        auto set = [&](ALenum e, float v, float lo, float hi) { alEffectf(effect, e, ok(v, lo, hi, lo)); };
        set(AL_EAXREVERB_DENSITY, room.density, 0, 1); set(AL_EAXREVERB_DIFFUSION, room.diffusion, 0, 1); set(AL_EAXREVERB_GAIN, room.gain, 0, 1); set(AL_EAXREVERB_GAINHF, room.hf, 0, 1); set(AL_EAXREVERB_DECAY_TIME, room.decay, .1f, 20);
        set(AL_EAXREVERB_DECAY_HFRATIO, room.hfRatio, .1f, 2); set(AL_EAXREVERB_REFLECTIONS_GAIN, room.early, 0, 3.16f); set(AL_EAXREVERB_REFLECTIONS_DELAY, room.earlyDelay, 0, .3f); set(AL_EAXREVERB_LATE_REVERB_GAIN, room.late, 0, 10);
        set(AL_EAXREVERB_LATE_REVERB_DELAY, room.lateDelay, 0, .1f); set(AL_EAXREVERB_ECHO_DEPTH, room.echo, 0, 1); alSloti(slot, AL_EFFECTSLOT_EFFECT, effect);
    }
    ALuint bufferOf(Sfx s) { // one of its takes, made into a buffer the first time
        const SfxDef& d = DEFS[(int)s]; const int k = d.variants ? rng.irange(0, d.variants - 1) : 0; const Sample& t = m.bank[(int)s][k]; if (!t.ready.load(std::memory_order_acquire)) return 0; ALuint& b = bufs[(int)s][k];
        if (!b) { alGenBuffers(1, &b); std::vector<int16_t> one; const int16_t* p = t.pcm.data(); if (t.channels > 1) { one.resize(t.frames); for (int i = 0; i < t.frames; i++) one[i] = (int16_t)((t.pcm[i * 2] + t.pcm[i * 2 + 1]) / 2); p = one.data(); } alBufferData(b, AL_FORMAT_MONO16, p, t.frames * 2, (ALsizei)t.rate); } return b; }
    void begin(const Wait& w, float shut) {
        const SfxDef& d = DEFS[(int)w.s]; const ALuint b = bufferOf(w.s); if (!b) return; const float dist = glm::length(w.pos - ear), worth = d.vol * w.vol * d.ref / (d.ref + std::max(0.f, dist - d.ref));
        Shot* best = nullptr; for (auto& s : shots) { ALint st = 0; alGetSourcei(s.src, AL_SOURCE_STATE, &st); if (st != AL_PLAYING && st != AL_PAUSED) { best = &s; break; } if (!best || s.worth < best->worth) best = &s; }
        if (best->worth > worth * 4) { ALint st = 0; alGetSourcei(best->src, AL_SOURCE_STATE, &st); if (st == AL_PLAYING) return; }
        alSourceStop(best->src); best->worth = worth; best->pos = w.pos; best->vehicle = (w.s >= Sfx::DoorOpen && w.s <= Sfx::Bump) || w.s == Sfx::Honk || w.s == Sfx::HonkLong; best->gain = d.vol * w.vol * LOUD * HEAD * lerpf(1.f, 0.74f, shutIn * saturate(d.duck * 2.f));
        alSourcei(best->src, AL_BUFFER, (ALint)b); alSourcei(best->src, AL_SOURCE_RELATIVE, AL_FALSE); at(best->src, w.pos, vec3(0)); alSourcef(best->src, AL_PITCH, ok(w.pitch * rng.range(1.f - d.jitter, 1.f + d.jitter), 0.3f, 3.f, 1.f));
        alSourcef(best->src, AL_GAIN, std::min(1.f, best->gain * AudioLevels::gain(best->vehicle ? g_settings.levels.cars : g_settings.levels.sfx))); nature(best->src, d.ref, d.send, 1.6f); muffled(best->src, dist < 2.5f || dist > 140.f ? WALL_NONE : ask(w.pos), dist < 2.5f ? 0.f : shut, d.send * lerpf(1.f, loudIn, shutIn)); alSourcePlay(best->src);
        if (d.duck > 0) { float was = m.duckAsk.load(), ask = std::max(was, d.duck * std::min(1.f, worth * 1.6f)); m.duckAsk.store(ask); }
    }
    std::vector<ALCint> wanted(int mode) const { std::vector<ALCint> a{ALC_FREQUENCY, 48000, ALC_MONO_SOURCES, LIVE + SHOTS + 2, ALC_MAX_AUXILIARY_SENDS, 1, ALC_OUTPUT_LIMITER_SOFT, loop && getenv("BK_NOLIMIT") ? ALC_FALSE : ALC_TRUE, ALC_HRTF_SOFT, mode == 0 ? ALC_FALSE : mode == 2 ? ALC_TRUE : ALC_DONT_CARE_SOFT}; if (loop) for (int v : {ALC_FORMAT_CHANNELS_SOFT, ALC_STEREO_SOFT, ALC_FORMAT_TYPE_SOFT, ALC_FLOAT_SOFT}) a.push_back(v); a.push_back(0); return a; }
    bool loop = false; std::string told;

public:
    const std::function<Barrier(vec3)>* wallTo = nullptr; Barrier ask(vec3 p) const;
    unsigned rate = 48000;
    explicit Spatial(AudioMixer& mix) : m(mix) {}
    ~Spatial() {
        if (ctx) { for (auto& l : live) if (l.src) { alSourceStop(l.src); alDeleteSources(1, &l.src); } for (auto& s : shots) if (s.src) { alSourceStop(s.src); alDeleteSources(1, &s.src); } for (auto& l : live) if (l.buf) alDeleteBuffers(1, &l.buf); alcMakeContextCurrent(nullptr); alcDestroyContext(ctx); }
        if (dev) alcCloseDevice(dev); if (lib) SDL_UnloadObject(lib);
    }
    bool open(bool offline) {
        loop = offline;
#if defined(SDL_PLATFORM_ANDROID)
        const std::string name = "libopenal.so";
#elif defined(_WIN32)
        const std::string name = std::string(SDL_GetBasePath() ? SDL_GetBasePath() : "") + "OpenAL32.dll";
#else
        const std::string name = std::string(SDL_GetBasePath() ? SDL_GetBasePath() : "") + "libopenal.so.1";
#endif
        if (!(lib = SDL_LoadObject(name.c_str()))) { LOGI("OpenAL is not there (%s): plain stereo", SDL_GetError()); return false; }
        bool all = get(alcOpenDevice, "alcOpenDevice"); all &= get(alcCloseDevice, "alcCloseDevice") & get(alcCreateContext, "alcCreateContext") & get(alcDestroyContext, "alcDestroyContext") & get(alcMakeContextCurrent, "alcMakeContextCurrent") & get(alcGetIntegerv, "alcGetIntegerv") & get(alcGetProcAddress, "alcGetProcAddress") & get(alcIsExtensionPresent, "alcIsExtensionPresent") & get(alcSuspendContext, "alcSuspendContext") & get(alcProcessContext, "alcProcessContext") & get(alGetProcAddress, "alGetProcAddress");
        all &= get(alGenSources, "alGenSources") & get(alDeleteSources, "alDeleteSources") & get(alSourcef, "alSourcef") & get(alSource3f, "alSource3f") & get(alSourcei, "alSourcei") & get(alSource3i, "alSource3i") & get(alGetSourcei, "alGetSourcei") & get(alSourcePlay, "alSourcePlay") & get(alSourceStop, "alSourceStop") & get(alSourcePause, "alSourcePause") & get(alGenBuffers, "alGenBuffers") & get(alDeleteBuffers, "alDeleteBuffers") & get(alBufferData, "alBufferData");
        all &= get(alListenerf, "alListenerf") & get(alListener3f, "alListener3f") & get(alListenerfv, "alListenerfv") & get(alSpeedOfSound, "alSpeedOfSound") & get(alDopplerFactor, "alDopplerFactor") & get(alDistanceModel, "alDistanceModel") & get(alGetError, "alGetError") & get(alGetString, "alGetString"); if (!all) { LOGE("OpenAL: this is another library"); return false; }
        if (loop) { alcLoopback = (LPALCLOOPBACKOPENDEVICESOFT)alcGetProcAddress(nullptr, "alcLoopbackOpenDeviceSOFT"); alcRender = (LPALCRENDERSAMPLESSOFT)alcGetProcAddress(nullptr, "alcRenderSamplesSOFT"); dev = alcLoopback ? alcLoopback(nullptr) : nullptr; } else dev = alcOpenDevice(nullptr);
        if (!dev) { LOGE("OpenAL: no device"); return false; } const auto attrs = wanted(g_settings.hrtf); ctx = alcCreateContext(dev, attrs.data()); if (!ctx || !alcMakeContextCurrent(ctx)) { LOGE("OpenAL: no context"); return false; }
        ALCint hz = 48000; alcGetIntegerv(dev, ALC_FREQUENCY, 1, &hz); rate = (unsigned)std::max(8000, (int)hz);
        ext(alBufferCallback, "alBufferCallbackSOFT"); alcReset = (LPALCRESETDEVICESOFT)alcGetProcAddress(dev, "alcResetDeviceSOFT"); alcPause = (LPALCDEVICEPAUSESOFT)alcGetProcAddress(dev, "alcDevicePauseSOFT"); alcResume = (LPALCDEVICERESUMESOFT)alcGetProcAddress(dev, "alcDeviceResumeSOFT"); alcReopen = (LPALCREOPENDEVICESOFT)alcGetProcAddress(dev, "alcReopenDeviceSOFT");
        if (!alBufferCallback) { LOGE("OpenAL: too old, it cannot pull sound"); return false; }
        if (alcIsExtensionPresent(dev, "ALC_EXT_EFX")) { ext(alGenEffects, "alGenEffects"); ext(alEffecti, "alEffecti"); ext(alEffectf, "alEffectf"); ext(alGenFilters, "alGenFilters"); ext(alFilteri, "alFilteri"); ext(alFilterf, "alFilterf"); ext(alGenSlots, "alGenAuxiliaryEffectSlots"); ext(alSloti, "alAuxiliaryEffectSloti"); ext(alSlotf, "alAuxiliaryEffectSlotf"); efx = alGenEffects && alGenFilters && alGenSlots && alSloti && alEffectf && alFilterf && alEffecti && alFilteri; }
        if (efx) { alGenEffects(1, &effect); alEffecti(effect, AL_EFFECT_TYPE, AL_EFFECT_EAXREVERB); alGenSlots(1, &slot); alGenFilters(1, &tone); alFilteri(tone, AL_FILTER_TYPE, AL_FILTER_LOWPASS); alGenFilters(1, &sendTone); alFilteri(sendTone, AL_FILTER_TYPE, AL_FILTER_LOWPASS); }
        loadZones(); m.start((float)rate); m.spatial = true; alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED); alSpeedOfSound(SOUND_SPEED); alDopplerFactor(1.f); alListenerf(AL_GAIN, 0.85f / HEAD);
        for (auto& s : shots) alGenSources(1, &s.src); alGenSources(1, &bell);
        for (int i = 0; i < LIVE; i++) { Live& l = live[i]; l.me = this; l.id = i; alGenSources(1, &l.src); alGenBuffers(1, &l.buf); alBufferCallback(l.buf, i == BED ? AL_FORMAT_STEREO_FLOAT32 : AL_FORMAT_MONO_FLOAT32, (ALsizei)rate, pull, &l); alSourcei(l.src, AL_BUFFER, (ALint)l.buf);
            if (i == BED) { alSourcei(l.src, AL_DIRECT_CHANNELS_SOFT, AL_REMIX_UNMATCHED_SOFT); alSourcei(l.src, AL_SOURCE_RELATIVE, AL_TRUE); alSourcef(l.src, AL_ROLLOFF_FACTOR, 0); alSourcef(l.src, AL_GAIN, 1 / 0.85f); alSourcef(l.src, AL_MAX_GAIN, 1.f); }
            else { alSourcef(l.src, AL_GAIN, HEAD); const bool siren = i >= SIREN && i < PLANE; nature(l.src, i == CAR ? 7.f : i < SIREN ? 4.5f : siren ? 16.f : i == PLANE ? 26.f : i == HELI ? 32.f : 2.2f, siren ? 0.5f : i < SIREN ? 0.3f : 0.25f, i >= PLANE ? 1.f : 1.8f);
                alSourcef(l.src, AL_SOURCE_RADIUS, i < SIREN ? 1.6f : i == DOOR ? 0.8f : i >= PLANE ? 4.f : 0.5f); if (siren) { alSourcef(l.src, AL_CONE_INNER_ANGLE, 130); alSourcef(l.src, AL_CONE_OUTER_ANGLE, 320); alSourcef(l.src, AL_CONE_OUTER_GAIN, 0.5f); if (efx) alSourcef(l.src, AL_CONE_OUTER_GAINHF, 0.45f); } } // the horn speaker looks forward
            alSourcePlay(l.src); }
        if (const ALenum e = alGetError()) LOGE("OpenAL: error %x while setting up", e);
        LOGI("OpenAL: %s, %u Hz, reverb %s, HRTF %s", alGetString(AL_VERSION), rate, efx ? "yes" : "no", status()); return true;
    }
    void update(const AudioScene& s) {
        if (!ctx) return; const double now = nowMs() * 0.001; const float dt = (float)clampf((float)(now - lastSeen), 0.f, 0.1f); lastSeen = now;
        if (static double look = 0; !loop && now > look) { look = now + 1; ALCint there = 1; if (alcIsExtensionPresent(dev, "ALC_EXT_disconnect")) alcGetIntegerv(dev, ALC_CONNECTED, 1, &there); if (!there && alcReopen) { const auto a = wanted(g_settings.hrtf); LOGI("OpenAL: the device is gone, opening another: %s", alcReopen(dev, nullptr, a.data()) ? "done" : "none"); } }
        alcSuspendContext(ctx); ear = safe(s.ear); vec3 f = safe(s.forward, 1.f), up(0, 1, 0); if (glm::length(f) < 0.1f) f = vec3(0, 0, 1); if (std::fabs(glm::normalize(f).y) > 0.99f) up = vec3(0, 0, 1); const vec3 v = safe(s.vel, 90.f); const float o[6] = {f.x, f.y, f.z, up.x, up.y, up.z};
        alListener3f(AL_POSITION, ear.x, ear.y, ear.z); alListener3f(AL_VELOCITY, v.x, v.y, v.z); alListenerfv(AL_ORIENTATION, o); const float shut = ok(s.muffle, 0, 1, 0); shutIn += ((s.zone == ZONE_OPEN ? 0.f : 1.f) - shutIn) * std::min(1.f, dt * 4.f); // tyres and wind hiss without end: in a closed place only their low part goes into the echo, or it fills it up
        for (int i = 0; i < AUDIO_CARS; i++) if (s.cars[i].key) { at(live[CAR + i].src, s.cars[i].pos, s.cars[i].vel); muffled(live[CAR + i].src, i ? s.cars[i].wall : WALL_NONE, i ? shut : shut * 0.3f, lerpf(0.3f, 0.16f, shutIn), &liveWall[CAR + i], dt); } // one's own engine comes through the floor, not the window
        for (int i = 0; i < AUDIO_SIRENS; i++) if (s.sirens[i].key) { at(live[SIREN + i].src, s.sirens[i].pos + vec3(0, 1.4f, 0), s.sirens[i].vel); const vec3 d = safe(s.sirens[i].vel, 90.f); if (glm::length(d) > 1.f) alSource3f(live[SIREN + i].src, AL_DIRECTION, d.x, d.y, d.z); muffled(live[SIREN + i].src, s.sirens[i].wall, shut, 0.5f, &liveWall[SIREN + i], dt); }
        if (s.plane > 0) { at(live[PLANE].src, s.planePos, s.planeVel); muffled(live[PLANE].src, WALL_NONE, shut, 0.25f, &liveWall[PLANE], dt); } if (s.heli) { at(live[HELI].src, s.heliPos, vec3(0)); muffled(live[HELI].src, s.heliWall, shut, 0.25f, &liveWall[HELI], dt); }
        if (s.radioOut > 0) { at(live[DOOR].src, s.radioPos, s.radioVel); muffled(live[DOOR].src, WALL_CAR, shut, 0.2f, &liveWall[DOOR], dt); } // through its own doors
        if (efx) rooms(s, std::max(dt, 1.f / 240));
        for (auto& q : shots) if (q.worth > 0) alSourcef(q.src, AL_GAIN, std::min(1.f, q.gain * AudioLevels::gain(q.vehicle ? g_settings.levels.cars : g_settings.levels.sfx)));
        for (size_t i = 0; i < waiting.size();) { if ((waiting[i].left -= dt) > 0) { i++; continue; } begin(waiting[i], shut); waiting[i] = waiting.back(); waiting.pop_back(); }
        alcProcessContext(ctx); tick();
    }
    void play(Sfx s, vec3 pos, float vol, float pitch) { // sound takes its time: what is far off is heard later
        const float d = glm::length(pos - ear); if (!std::isfinite(d) || d > DEFS[(int)s].reach || waiting.size() > 60) return; waiting.push_back({s, pos, vol, pitch, d > 6.f ? d / SOUND_SPEED : 0.f}); }
    void pause(bool p) {
        if (!ctx) return; if (testAt >= 0) tick(); if (p == paused) return; paused = p; alcSuspendContext(ctx);
        for (auto& l : live) p ? alSourcePause(l.src) : alSourcePlay(l.src); for (auto& s : shots) { ALint st = 0; alGetSourcei(s.src, AL_SOURCE_STATE, &st); if (p && st == AL_PLAYING) alSourcePause(s.src); if (!p && st == AL_PAUSED) alSourcePlay(s.src); } alcProcessContext(ctx);
        if (p && testAt < 0 && alcPause) alcPause(dev); if (!p && alcResume) alcResume(dev);
    }
    void reset(int mode) { if (!alcReset) return; const auto a = wanted(mode); if (!alcReset(dev, a.data())) LOGE("OpenAL: the device refused the change"); LOGI("OpenAL: HRTF asked %d, now %s", mode, status()); }
    const char* status() const { ALCint s = 0; alcGetIntegerv(dev, ALC_HRTF_STATUS_SOFT, 1, &s); return s == ALC_HRTF_ENABLED_SOFT || s == ALC_HRTF_REQUIRED_SOFT || s == ALC_HRTF_HEADPHONES_DETECTED_SOFT ? "in use" : s == ALC_HRTF_DENIED_SOFT ? "refused by the device" : s == ALC_HRTF_UNSUPPORTED_FORMAT_SOFT ? "not with these speakers" : "not in use"; }
    // ---- the test: one chime from each side in turn, also while the game stands still
    void chime() { testAt = 0; testNext = nowMs() * 0.001 + 0.1; if (alcResume) alcResume(dev); }
    const char* said() const { static const char* N[] = {"", "Left", "Right", "Front", "Behind", "Above"}; return testAt < 1 || testAt > 5 ? nullptr : N[testAt]; }
    void tick() {
        if (testAt < 0 || nowMs() * 0.001 < testNext) return; static const vec3 P[] = {{-2, 0, 0}, {2, 0, 0}, {0, 0, -2}, {0, 0, 2}, {0, 2, 0}};
        if (testAt >= 5) { testAt = -1; if (paused && alcPause) alcPause(dev); return; }
        if (const ALuint b = bufferOf(Sfx::Chime)) { alSourceStop(bell); alSourcei(bell, AL_BUFFER, (ALint)b); alSourcei(bell, AL_SOURCE_RELATIVE, AL_TRUE); const vec3 p = P[testAt]; alSource3f(bell, AL_POSITION, p.x, p.y, p.z); alSourcef(bell, AL_REFERENCE_DISTANCE, 2.f); alSourcef(bell, AL_GAIN, 0.5f); alSourcePlay(bell); }
        testAt++; testNext = nowMs() * 0.001 + 1.0;
    }
    void render(float* out, int n) { if (alcRender) alcRender(dev, out, n); } // tests: no device
    ALenum error() { return alGetError(); }
    void testAt3(vec3 p) { if (const ALuint b = bufferOf(Sfx::Chime)) { alSourceStop(bell); alSourcei(bell, AL_BUFFER, (ALint)b); alSourcei(bell, AL_SOURCE_RELATIVE, AL_TRUE); alSource3f(bell, AL_POSITION, p.x, p.y, p.z); alSourcef(bell, AL_REFERENCE_DISTANCE, 2.f); alSourcePlay(bell); } }
};
