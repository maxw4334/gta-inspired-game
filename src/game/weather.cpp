#include "game/weather.h"
#include <algorithm>

// Daily convection: Florida-style afternoon thunderstorms, with a little activity overnight offshore.
static float convection(float hour) {
    float d = (hour - 15.5f) / 2.4f;
    return 0.2f + 0.7f * std::exp(-d * d);
}

float StormCell::intensity() const {
    float a = age / life;
    return peak * smoothstepf(0.f, 0.22f, a) * (1.f - smoothstepf(0.72f, 1.f, a));
}

void Weather::init(uint32_t seed, std::function<float(float, float)> h) {
    rng = Rng(seed);
    heightAt = std::move(h);
    wet.assign(MAP_N * MAP_N, 0.f);
    map.assign(MAP_N * MAP_N * 4, 0);
    humidity = humidityTarget = rng.range(0.15f, 0.65f);
    humidityTimer = rng.range(240, 600);
    stormWait = rng.range(900, 2200); // no session starts with one
    windAngle = windAngleTarget = PI + rng.range(-0.7f, 0.7f); // trade winds from the east
    windBase = rng.range(3, 7);
}

void Weather::spawnCell(bool inland, bool storm, vec2 at, bool forced) {
    StormCell c;
    c.storm = storm;
    vec2 dir = glm::normalize(drift);
    if (forced) {
        c.pos = at;
        c.vel = drift * 0.1f;
        c.life = 1500;
        c.age = c.life * 0.25f; // already mature
        c.radius = storm ? 1400.f : 1100.f;
        c.peak = storm ? 1.f : 0.7f;
        c.forced = true;
    } else if (inland) {
        // pop-up storm growing in place over land (sea-breeze convergence)
        c.pos = at;
        c.vel = drift * 0.35f;
        c.life = rng.range(300, 620);
        c.radius = storm ? rng.range(800, 1200) : rng.range(500, 850);
        c.peak = storm ? rng.range(0.85f, 1.f) : rng.range(0.4f, 0.7f);
    } else {
        // forms offshore upwind and crosses the map
        vec2 perp(-dir.y, dir.x);
        c.pos = -dir * 3600.f + perp * rng.range(-2300.f, 2300.f);
        c.vel = drift * rng.range(0.9f, 1.3f);
        c.life = clampf(7600.f / std::max(glm::length(c.vel), 1.f) * rng.range(0.8f, 1.1f), 420.f, 1100.f);
        c.radius = storm ? rng.range(900, 1500) : rng.range(600, 1000);
        c.peak = storm ? rng.range(0.85f, 1.f) : rng.range(0.35f, 0.7f);
    }
    c.strikeTimer = rng.range(2, 8);
    cells.push_back(c);
}

void Weather::setMode(WeatherMode m, vec2 focus) {
    forceMode = m;
    for (auto& c : cells) if (c.forced) { c.forced = false; c.vel = drift; c.age = std::max(c.age, c.life * 0.75f); }
    if (m == WeatherMode::Clear) {
        for (auto& c : cells) c.age = std::max(c.age, c.life * 0.8f); // fade out what's there
    } else if (m == WeatherMode::Rain || m == WeatherMode::Storm) {
        spawnCell(false, m == WeatherMode::Storm, focus, true);
    }
}

float Weather::baseCloud(vec2 p, float hour) const {
    // fair-weather cumulus field drifting with the steering wind; thicker on humid afternoons
    vec2 q = (p - cloudOffset) / 2200.f;
    float f = fbm2(q.x, q.y, 3, 777) * 0.5f + 0.5f;
    float c0 = humidity * (0.62f + 0.45f * convection(hour));
    if (forceMode == WeatherMode::Clear) c0 *= 0.3f;
    return saturate(c0 * (0.4f + 1.2f * f));
}

// Domain-warped distance so cells are ragged blobs rather than discs.
static float cellDist(const StormCell& c, vec2 p, float r) {
    vec2 q = (p - c.pos) / r;
    float wx = valueNoise2(p.x / 700.f + c.pos.y * 0.001f, p.y / 700.f, 91);
    float wz = valueNoise2(p.x / 700.f, p.y / 700.f + c.pos.x * 0.001f, 92);
    return glm::length(q + vec2(wx, wz) * 0.35f);
}

static float cellRain(const StormCell& c, vec2 p, float I) {
    float r = c.radius * (0.6f + 0.4f * smoothstepf(0.f, 0.4f, c.age / c.life));
    float d = cellDist(c, p, r);
    return I * (1.f - smoothstepf(0.2f, 1.f, d));
}

float Weather::rainAt(vec2 p) const {
    float sum = 0;
    for (auto& c : cells) sum += cellRain(c, p, c.intensity());
    if (sum <= 0) return 0;
    vec2 q = (p - cloudOffset) / 450.f;
    float n = valueNoise2(q.x, q.y, 31) * 0.5f + 0.5f;  // ragged edges, heavier cores
    return saturate(sum * (0.65f + 0.7f * n));
}

float Weather::cloudAt(vec2 p) const {
    float c = baseCloud(p, hourNow);
    for (auto& s : cells) {
        float a = s.age / s.life;
        float env = smoothstepf(0.f, 0.12f, a) * (1.f - smoothstepf(0.85f, 1.f, a)); // cloud shield builds before the rain
        float d = cellDist(s, p, s.radius);
        float k = env * (1.f - smoothstepf(0.6f, 1.4f, d)) * (s.storm ? 1.f : 0.85f);
        c = 1.f - (1.f - c) * (1.f - k);
    }
    return saturate(c);
}

float Weather::stormAt(vec2 p) const {
    float s = 0;
    for (auto& c : cells) if (c.storm) s = std::max(s, cellRain(c, p, c.intensity()) * 1.2f);
    return saturate(s);
}

float Weather::wetnessAt(vec2 p) const {
    int x = (int)((p.x - MAP_ORIGIN) / MAP_SIZE * MAP_N), y = (int)((p.y - MAP_ORIGIN) / MAP_SIZE * MAP_N);
    if (x < 0 || y < 0 || x >= MAP_N || y >= MAP_N) return 0;
    return wet[y * MAP_N + x];
}

// Refreshes a few rows per call (a full pass every ~0.5 s) so no single frame pays for the whole map.
void Weather::rebuildMap(float dt) {
    bool sunny = hourNow > 7 && hourNow < 18.5f;
    float cell = MAP_SIZE / MAP_N;
    int rows = std::min(MAP_N, std::max(1, (int)std::ceil(MAP_N * dt / 0.5f)));
    if (rowTime.size() != MAP_N) rowTime.assign(MAP_N, time);
    for (int k = 0; k < rows; k++) {
        int y = rowCursor;
        float rowDt = (float)(time - rowTime[y]);
        rowTime[y] = time;
        if (++rowCursor >= MAP_N) { rowCursor = 0; mapDirty = true; }
        for (int x = 0; x < MAP_N; x++) {
            vec2 p(MAP_ORIGIN + (x + 0.5f) * cell, MAP_ORIGIN + (y + 0.5f) * cell);
            float r = rainAt(p), c = cloudAt(p), s = stormAt(p);
            float& w = wet[y * MAP_N + x];
            if (r > 0.03f) w += r * rowDt / 35.f;                           // soaked after ~half a minute of downpour
            else w -= rowDt * (sunny ? (1.f - c * 0.35f) / 80.f : 1.f / 150.f); // dries in a minute or two of daylight
            w = saturate(w);
            uint8_t* px = &map[(y * MAP_N + x) * 4];
            px[0] = (uint8_t)(c * 255.f + 0.5f);
            px[1] = (uint8_t)(r * 255.f + 0.5f);
            px[2] = (uint8_t)(w * 255.f + 0.5f);
            px[3] = (uint8_t)(s * 255.f + 0.5f);
        }
    }
}

void Weather::strike(StormCell& c, vec3 listener) {
    float r = c.radius * 0.6f * std::sqrt(rng.f());
    float a = rng.range(0, 2 * PI);
    vec2 p = c.pos + vec2(std::cos(a), std::sin(a)) * r;
    float dist = glm::length(p - vec2(listener.x, listener.z));
    if (dist > 6000.f) return; // too far to matter
    float ground = heightAt ? std::max(heightAt(p.x, p.y), 0.f) : 0.f;
    bool bolt = dist < 9000.f && rng.chance(0.6f); // the rest are in-cloud flashes
    flashPeak = saturate(1.2f - dist / 3800.f) * (bolt ? 1.f : 0.6f);
    flashT = 0;
    strikePos = vec3(p.x, ground, p.y);
    if (bolt) { boltTime = 0.5f; boltSeed = rng.next(); }
    thunder.push_back({dist / 343.f, saturate(1.1f - dist / 5200.f) * (bolt ? 1.f : 0.7f), dist < 1100.f ? 0 : dist < 4200.f ? 1 : 2});
}

void Weather::update(float dt, float hour, vec3 listener) {
    if (dt <= 0) return;
    time += dt;
    hourNow = hour;
    float conv = convection(hour);

    // slow changes of regime and wind
    humidityTimer -= dt;
    if (humidityTimer <= 0) {
        float r = rng.f();
        humidityTarget = r < 0.45f ? rng.range(0.1f, 0.3f) : (r < 0.88f ? rng.range(0.3f, 0.6f) : rng.range(0.7f, 1.f));
        humidityTimer = rng.range(240, 600);
        windAngleTarget = PI + rng.range(-0.9f, 0.9f);
        windBase = rng.range(2.5f, 7.5f);
    }
    humidity += (humidityTarget - humidity) * (1.f - std::exp(-dt / 200.f));
    windAngle += (windAngleTarget - windAngle) * (1.f - std::exp(-dt / 120.f));
    vec2 dir(std::cos(windAngle), std::sin(windAngle));
    drift = dir * (6.f + humidity * 6.f);
    cloudOffset += drift * dt;

    // cells
    for (auto& c : cells) { c.age += dt; c.pos += c.vel * dt; }
    cells.erase(std::remove_if(cells.begin(), cells.end(), [](const StormCell& c) { return c.age >= c.life; }), cells.end());
    vec2 lp(listener.x, listener.z);
    if (forceMode == WeatherMode::Rain || forceMode == WeatherMode::Storm) {
        bool have = false;
        for (auto& c : cells) if (c.forced && glm::length(c.pos - lp) < c.radius * 0.45f && c.age < c.life * 0.7f) have = true;
        if (!have) {
            for (auto& c : cells) if (c.forced) { c.forced = false; c.age = std::max(c.age, c.life * 0.75f); }
            spawnCell(false, forceMode == WeatherMode::Storm, lp, true);
        }
    } else if (forceMode == WeatherMode::Dynamic) {
        spawnTimer -= dt;
        stormWait -= dt;
        if (spawnTimer <= 0) {
            spawnTimer = rng.range(60, 160);
            float p = humidity * conv;
            int maxCells = 1 + (int)(2.f * p + 0.4f);
            if ((int)cells.size() < maxCells && rng.chance(0.30f + 0.6f * p)) {
                // mostly plain showers. A thunderstorm is an event: one at a time, and long gaps between them
                bool storm = stormWait <= 0 && p > 0.08f && rng.chance(0.30f + 0.5f * p);
                if (storm) stormWait = rng.range(2000, 4200);
                bool inland = rng.chance(0.55f * smoothstepf(0.4f, 0.8f, conv));
                vec2 at(0);
                if (inland) {
                    inland = false;
                    for (int k = 0; k < 24 && heightAt; k++) {
                        vec2 q(rng.range(-1800, 1800), rng.range(-1800, 1800));
                        if (heightAt(q.x, q.y) > 1.f) { at = q; inland = true; break; }
                    }
                }
                spawnCell(inland, storm, at, false);
            }
        }
    }

    // lightning
    for (auto& c : cells) {
        float I = c.intensity();
        if (!c.storm || I < 0.45f) continue;
        c.strikeTimer -= dt * I;
        if (c.strikeTimer <= 0) { c.strikeTimer = rng.range(6, 20); strike(c, listener); }
    }
    flashT += dt;
    {
        float t = flashT;
        float f = std::exp(-t * 18.f);
        if (t > 0.12f) f += 0.7f * std::exp(-(t - 0.12f) * 14.f);
        if (t > 0.3f) f += 0.5f * std::exp(-(t - 0.3f) * 9.f);
        flash = flashPeak * std::min(f, 1.f);
    }
    boltTime = std::max(0.f, boltTime - dt);
    for (auto& t : thunder) t.delay -= dt;

    // wind at the listener: base flow, gusts that rise with storminess, outflow ahead of storm cells
    gustPhase += dt;
    float gust = 1.f + 0.3f * std::sin(gustPhase * 0.7f) * std::sin(gustPhase * 1.9f + 1.f) + 0.15f * std::sin(gustPhase * 3.1f);
    vec2 w = dir * windBase * gust;
    for (auto& c : cells) {
        vec2 d = lp - c.pos;
        float dl = glm::length(d);
        float I = c.intensity() * (c.storm ? 1.f : 0.5f);
        if (dl > 1.f) w += d / dl * I * 13.f * (1.f - smoothstepf(c.radius * 0.4f, c.radius * 2.f, dl)) * gust;
    }
    wind = w;
    windStrength = saturate(glm::length(w) / 18.f);

    // local values (smoothed so walking through an edge is gradual)
    float k = 1.f - std::exp(-dt * 0.8f);
    localRain += (rainAt(lp) - localRain) * k;
    localCloud += (cloudAt(lp) - localCloud) * k;
    localStorm += (stormAt(lp) - localStorm) * k;
    localWet = wetnessAt(lp);

    rebuildMap(dt);
}

void Weather::prewarm(float seconds, float hour, vec3 listener) {
    for (float t = 0; t < seconds; t += 1.f) update(1.f, hour, listener);
    thunder.clear();
    flashPeak = 0; boltTime = 0;
    localRain = rainAt(vec2(listener.x, listener.z));
    localCloud = cloudAt(vec2(listener.x, listener.z));
    localStorm = stormAt(vec2(listener.x, listener.z));
}

const char* Weather::describe() const {
    if (localStorm > 0.3f && localRain > 0.25f) return "Thunderstorm";
    if (localRain > 0.5f) return "Heavy rain";
    if (localRain > 0.1f) return "Rain";
    if (localCloud > 0.75f) return "Overcast";
    if (localCloud > 0.4f) return "Partly cloudy";
    return hourNow > 7 && hourNow < 19 ? "Sunny" : "Clear";
}
