#pragma once
// Shared basics: math types, logging, small helpers.
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <string>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

using glm::vec2; using glm::vec3; using glm::vec4;
using glm::mat3; using glm::mat4; using glm::quat;
using glm::ivec2; using glm::dvec3;

void logInfo(const char* fmt, ...);
void logError(const char* fmt, ...);
// Per-frame CPU timings in milliseconds (filled by main loop, game and renderer; shown by the FPS overlay).
// How close the device is to slowing itself down from heat: 1 is where it starts in earnest (Android only; < 0: not known).
inline float g_heat = -1.f;
struct FrameProfile { float frame = 0, events = 0, update = 0, physics = 0, stream = 0, render = 0, wait = 0, present = 0; int physSteps = 0;
    float gpu = 0, gpuShadow = 0, gpuWorld = 0, gpuPost = 0, gpuRich = 0; }; // GPU times are those of a frame or two ago (0: not measured)
extern FrameProfile g_prof;
double nowMs();
// --profile: where the time of a frame goes, by name. lap("x") counts everything since the last lap as x.
void lap(const char* name); void lapReport(); extern bool g_laps;
const std::string& lastErrorMessage(); // most recent LOGE text (for error dialogs)
std::string logFilePath();
#define LOGI(...) logInfo(__VA_ARGS__)
#define LOGE(...) logError(__VA_ARGS__)

// Reads a file shipped with the game (desktop: next to the exe; Android: APK assets).
bool loadGameFile(const char* relPath, std::string& out);
// Writable folder for saves/settings/screenshots.
std::string userDataPath(const char* file);

constexpr float PI = 3.14159265358979f;

inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float saturate(float v) { return clampf(v, 0.f, 1.f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstepf(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline float expDecay(float rate, float dt) { return 1.f - std::exp(-rate * dt); } // frame-rate independent smoothing factor
inline float wrapAngle(float a) { while (a > PI) a -= 2 * PI; while (a < -PI) a += 2 * PI; return a; }

// Deterministic hashing / noise used by world generation and shaders mirror these.
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x;
}
inline uint32_t hash2i(int x, int y, uint32_t seed = 0) {
    return hash32((uint32_t)x * 0x9E3779B1u ^ hash32((uint32_t)y + 0x632BE5ABu + seed));
}
inline float hashf(uint32_t h) { return (h & 0xFFFFFF) / float(0x1000000); }
inline float hash2f(int x, int y, uint32_t seed = 0) { return hashf(hash2i(x, y, seed)); }

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 1) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 11); }
    float f() { return (next() & 0xFFFFFF) / float(0x1000000); }
    float range(float a, float b) { return a + (b - a) * f(); }
    int irange(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
    float n() { return f() * 2.f - 1.f; }
    bool chance(float p) { return f() < p; }
};

float valueNoise2(float x, float y, uint32_t seed);
float fbm2(float x, float y, int octaves, uint32_t seed);
