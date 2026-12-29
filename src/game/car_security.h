#pragma once
#include "shop_incident.h"
#include <string>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace theft {
enum class Level { Open, Locked, Alarm, Tracker };
inline Level level(unsigned slot, bool premium) {
    // Re-streaming a block must not reroll its locks or consume traffic RNG.
    unsigned x = (slot + 13u) * 2654435761u;
    unsigned roll = (x ^ (x >> 16)) % 100u;
    if (premium) return roll < 70 ? Level::Tracker : Level::Alarm;
    return roll < 15 ? Level::Open : roll < 45 ? Level::Locked :
           roll < 85 ? Level::Alarm : Level::Tracker;
}
enum class theftStage { None, Door, SlimJim, Smash, Hotwire, Done, Cancelled };
struct Attempt {
    bool active = false;
    uint32_t id = 0;
    Level tier = Level::Open;
    float elapsed = 0;
    bool premium = false, loud = false;
    theftStage stage = theftStage::None;
    void begin(uint32_t car, Level level, bool keyless) {
        *this = {};
        id = car; tier = level; premium = keyless;
        active = true; stage = theftStage::Door;
    }
    void cancel() { active = false; elapsed = 0; stage = theftStage::Cancelled; }
    float duration() const {
        return stage == theftStage::Smash ? 0.42f : stage == theftStage::SlimJim ? 2.1f :
               stage == theftStage::Hotwire ? (premium ? 3.6f : 1.9f) : 0.f;
    }
    float progress() const { return duration() ? std::min(1.f, elapsed / duration()) : 0.f; }
    // True once, to request the ordinary seat transfer. Ignition waits for seating.
    bool door(float dt, bool slim, bool smash, bool valid) {
        if (!active || stage == theftStage::Hotwire) return false;
        if (!valid) { cancel(); return false; }
        if (stage == theftStage::Door) {
            if (!slim && !smash) return false;
            loud = smash;
            stage = loud ? theftStage::Smash : theftStage::SlimJim;
        }
        elapsed += dt;
        if (progress() < 1) return false;
        elapsed = 0; stage = theftStage::Hotwire;
        return true;
    }
    void cabin(float dt, bool seated, bool cloner) {
        if (!active || stage != theftStage::Hotwire || !seated) return;
        elapsed += dt;
        if ((premium && cloner) || progress() >= 1) { active = false; stage = theftStage::Done; }
    }
};
enum class Tracker { None, Standard, Advanced };
struct Device {
    uint32_t id;
    float alarm = 0, horn = 0, progress = 0;
    int pulses = 0; // nonzero while installed, no finite ping allowance
    bool beep = false, ping = false;
    void arm(bool premium) { pulses = premium ? 2 : 1; progress = 0; }
    Tracker tracker() const { return !pulses ? Tracker::None : pulses == 2 ? Tracker::Advanced : Tracker::Standard; }
    void tick(float dt, bool driving, float metresPerSecond) {
        beep = ping = false;
        if (alarm > 0) {
            alarm -= dt;
            horn -= dt;
            if (horn <= 0) { beep = true; horn += 0.85f; }
        }
        if (!driving || tracker() != Tracker::Advanced || metresPerSecond >= 10.f) { progress = 0; return; }
        progress += dt;
        if (progress >= 5.f) { ping = true; progress = 0; }
    }
};
struct vehicleCardData {
    std::string access, security, tracker;
    int sellValue = 0, registrationCost = 0, buyer = -1;
    bool interested(int kind) const { return buyer == kind && sellValue > 0; }
};
struct Security {
    shop_loot::Goods goods;
    shop_loot::Incident shop;
    std::vector<double> storeRestock;
    Attempt attempt;
    bool pending = false, quiet = false, cleanJob = false, keyCloner = false;
    std::vector<Device> devices;
    std::vector<uint32_t> ignitionLocks;
    bool locked(uint32_t id) const { return std::find(ignitionLocks.begin(), ignitionLocks.end(), id) != ignitionLocks.end(); }
    void unlock(uint32_t id) {
        ignitionLocks.erase(std::remove(ignitionLocks.begin(), ignitionLocks.end(), id), ignitionLocks.end());
    }
    Tracker tracker(uint32_t id) const {
        for (const auto& d : devices) if (d.id == id && d.pulses) return d.tracker();
        return Tracker::None;
    }
    bool tracked(uint32_t id) const { return tracker(id) != Tracker::None; }
    bool strip(uint32_t id) {
        bool changed = false;
        for (auto& d : devices) if (d.id == id && d.pulses) {
            d.pulses = 0; d.ping = false; d.progress = 0; changed = true;
        }
        return changed;
    }
    vehicleCardData card(uint32_t id, int price, float condition, bool kept, bool eligible, const std::string& model) const;
};
}
