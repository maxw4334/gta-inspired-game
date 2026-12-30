#include "core/common.h"
#include <SDL3/SDL.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

FrameProfile g_prof;
bool g_laps = false;
static std::vector<std::pair<const char*, double>> lapSums; static double lapAt = 0; static int lapFrames = 0;
void lap(const char* name) {
    if (!g_laps) return;
    const double t = nowMs();
    if (!name) { lapAt = t; lapFrames++; return; } // a new frame
    for (auto& l : lapSums) if (l.first == name || !strcmp(l.first, name)) { l.second += t - lapAt; lapAt = nowMs(); return; }
    lapSums.push_back({name, t - lapAt}); lapAt = nowMs();
}
void lapReport() { for (auto& l : lapSums) LOGI("lap %-12s %7.3f ms", l.first, l.second / std::max(lapFrames, 1)); }
double nowMs() { return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency(); }
static std::string g_lastError;
const std::string& lastErrorMessage() { return g_lastError; }

// Where breakaway.log goes. On Android this is the app's external files folder
// (Android/data/com.breakaway.game/files), which is reachable over USB, unlike internal storage.
std::string logFilePath() {
#ifdef SDL_PLATFORM_ANDROID
    if (const char* ext = SDL_GetAndroidExternalStoragePath()) return std::string(ext) + "/breakaway.log";
#endif
    return userDataPath("breakaway.log");
}

static void logv(SDL_LogPriority pri, const char* fmt, va_list ap) {
    char buf[2048];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    SDL_LogMessage(SDL_LOG_CATEGORY_APPLICATION, pri, "%s", buf);
    if (pri >= SDL_LOG_PRIORITY_ERROR) g_lastError = buf;
    static FILE* f = nullptr;
    static bool tried = false;
    if (!tried) { tried = true; f = fopen(logFilePath().c_str(), "w"); }
    if (f) { fprintf(f, "%s\n", buf); fflush(f); }
}
void logInfo(const char* fmt, ...) { va_list ap; va_start(ap, fmt); logv(SDL_LOG_PRIORITY_INFO, fmt, ap); va_end(ap); }
void logError(const char* fmt, ...) { va_list ap; va_start(ap, fmt); logv(SDL_LOG_PRIORITY_ERROR, fmt, ap); va_end(ap); }

bool loadGameFile(const char* relPath, std::string& out) {
    std::string path;
#ifdef SDL_PLATFORM_ANDROID
    // data/ is packaged as the root of the APK's assets folder, and SDL reads relative paths from there.
    path = relPath;
    if (path.rfind("data/", 0) == 0) path = path.substr(5);
#else
    const char* base = SDL_GetBasePath();
    path = std::string(base ? base : "") + relPath;
#endif
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) { return false; }
    out.assign((const char*)data, size);
    SDL_free(data);
    return true;
}

std::string userDataPath(const char* file) {
#if !defined(__ANDROID__) && !defined(SDL_PLATFORM_ANDROID)
    // tests/compare_graphics.py gives each child process its own settings and log.
    static const std::string capture = [] {
        const char* p = std::getenv("BK_CAPTURE_DIR");
        return p && *p ? std::string(p) + "/" : std::string{};
    }();
    if (!capture.empty()) return capture + file;
#endif
    static std::string dir;
    if (dir.empty()) {
        char* p = SDL_GetPrefPath("Breakaway", "Breakaway");
        dir = p ? p : "./";
        SDL_free(p);
    }
    return dir + file;
}

static float smooth(float t) { return t * t * (3 - 2 * t); }
float valueNoise2(float x, float y, uint32_t seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = smooth(x - xi), fy = smooth(y - yi);
    float a = hash2f(xi, yi, seed), b = hash2f(xi + 1, yi, seed);
    float c = hash2f(xi, yi + 1, seed), d = hash2f(xi + 1, yi + 1, seed);
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy) * 2.f - 1.f;
}
float fbm2(float x, float y, int octaves, uint32_t seed) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; i++) {
        sum += valueNoise2(x, y, seed + i * 131) * amp; norm += amp;
        x *= 2.03f; y *= 2.03f; amp *= 0.5f;
    }
    return sum / norm;
}
