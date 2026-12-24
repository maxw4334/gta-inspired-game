#pragma once
// Regional weather: storm cells that form offshore or over land, drift across the map with the steering wind,
// grow and decay. Rain, cloud cover and ground wetness are fields over the map (uploaded to the GPU as a
// small texture), so it can pour on the keys while downtown stays dry.
#include "core/common.h"
#include <functional>

enum class WeatherMode { Dynamic = 0, Clear, Rain, Storm, Count };

struct StormCell {
    vec2 pos{0}, vel{0};
    float radius = 800, peak = 0.6f, age = 0, life = 600;
    bool storm = false;
    bool forced = false;
    float strikeTimer = 5;
    float intensity() const; // 0..1 envelope × peak
};

constexpr float CLOUD_BASE_H = 1100.f; // lightning starts here (below the 1500 m cloud layer the shaders draw)

struct ThunderEvent { float delay, volume; int range; }; // range 0 right here, 1 a mile or two off, 2 far away

class Weather {
public:
    static constexpr int MAP_N = 128;
    static constexpr float MAP_ORIGIN = -4096.f, MAP_SIZE = 8192.f; // covers the map plus the sea around it

    void init(uint32_t seed, std::function<float(float, float)> heightAt);
    void setMode(WeatherMode m, vec2 focus);
    WeatherMode mode() const { return forceMode; }
    // Advance. `hour` drives the daily convection cycle; `listener` is the camera position.
    void update(float dt, float hour, vec3 listener);
    // Run the simulation forward quickly (start-up, so rain has already wet the ground).
    void prewarm(float seconds, float hour, vec3 listener);

    float rainAt(vec2 p) const;
    float cloudAt(vec2 p) const;
    float stormAt(vec2 p) const;
    float wetnessAt(vec2 p) const;

    // Values at the listener (smoothed).
    float localRain = 0, localCloud = 0, localStorm = 0, localWet = 0;
    vec2 wind{0};          // ground wind incl. gusts (m/s, world xz)
    float windStrength = 0; // 0..1
    vec2 cloudOffset{0};    // integrated cloud drift, for the shaders' cloud noise
    vec2 drift{-8, 0};      // steering flow cells and clouds move with

    // Lightning
    float flash = 0;        // 0..1 scene brightening at the listener
    vec3 strikePos{0};
    float boltTime = 0;     // > 0 while a bolt is visible
    uint32_t boltSeed = 0;
    std::vector<ThunderEvent> thunder; // pending, delays count down; game hands due ones to audio

    std::vector<StormCell> cells;
    std::vector<uint8_t> map;  // RGBA8: R cloud, G rain, B wetness, A storm
    bool mapDirty = true;
    const char* describe() const;

private:
    Rng rng{99};
    std::function<float(float, float)> heightAt;
    WeatherMode forceMode = WeatherMode::Dynamic;
    float humidity = 0.5f, humidityTarget = 0.5f, humidityTimer = 0;
    float windAngle = PI, windAngleTarget = PI, windBase = 5;
    float stormWait = 0, spawnTimer = 20, gustPhase = 0, flashT = 10, flashPeak = 0;
    double time = 0;
    std::vector<float> wet;
    std::vector<double> rowTime;
    int rowCursor = 0;
    float baseCloud(vec2 p, float hour) const;
    float hourNow = 12;
    void spawnCell(bool inland, bool storm, vec2 at, bool forced);
    void rebuildMap(float dt);
    void strike(StormCell& c, vec3 listener);
};
