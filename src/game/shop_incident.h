#pragma once
#include "shop_loot.h"
#include <string>

namespace shop_loot {
struct Config {
    Tier securityTier = Tier::Low;
    struct Range { int low, high; } takeRange{45,125};
    bool hasValuables = false, hasDVR = true, hasKeypad = true;
    int backRoomLoot = 180;
};
inline Config defaults(Tier tier) {
    if (tier == Tier::High) return {tier,{110,260},true,true,true,380};
    if (tier == Tier::Medium) return {tier,{70,180},true,true,true,250};
    return {};
}
enum class Staff { Greet, Threaten, Hesitate, HandOver, Flee, Draw, Rush, Defuse };
struct Incident {
    int store = -1;
    float timeAtCounter = 0;
    bool workerMoved = false;
    int registerAmount = 0;
    bool counterJob = false;
    Config config;
    Staff staff = Staff::Greet;
    Response response = Response::Comply;
    bool footageDestroyed = false, securityDisarmed = false;
    bool suspectRecognized = false, weaponSpotted = false, vehicleRecognized = false;
    bool masked = false, loud = false, outside = false, dispatched = false;
    bool till = false, desk = false;
    int cashTake = 0, baggedValuables = 0;
    unsigned vehicleId = 0;
    std::string clothing, vehicle;
    float remaining = -1, variation = 0, reactionTime = 0;
    bool active() const { return store >= 0 && !dispatched; }
    bool begin(int index, Config settings, int roll, int jitter) {
        if (index < 0 || (active() && (loud || cashTake || baggedValuables || remaining >= 0))) return false;
        *this = {};
        store = index; config = settings;
        const int low = std::max(0,settings.takeRange.low);
        const int span = std::max(low,settings.takeRange.high) - low;
        registerAmount = low + int((static_cast<long long>(span)*std::clamp(jitter,0,99))/99);
        response = reaction(roll, config.securityTier);
        variation = std::clamp(jitter,0,99)/99.f;
        return true;
    }
    bool begin(int index, Tier tier, int roll, int jitter) { return begin(index, defaults(tier), roll, jitter); }
    void identify(const std::string& seen, bool covered) {
        if (!active() || footageDestroyed) return;
        clothing = seen; masked = covered;
        suspectRecognized = covered || !seen.empty();
    }
    void removeDisguise() { if (masked) { masked = suspectRecognized = false; clothing.clear(); } }
    void spotVehicle(unsigned id, const std::string& seen) {
        vehicleId = id; vehicle = seen; vehicleRecognized = !seen.empty();
    }
    void respray(unsigned id) {
        if (vehicleRecognized && vehicleId == id) { vehicleRecognized = false; vehicle.clear(); }
    }
    void escalate() {
        if (!active() || loud) return;
        loud = true;
        const float delay = 15.f + 10.f*variation;
        remaining = remaining < 0 ? delay : std::min(remaining,delay);
    }
    void alarm() { if (config.hasKeypad && !securityDisarmed) escalate(); }
    void threaten(float distance) {
        if (!active() || outside || weaponSpotted) return;
        weaponSpotted = true; escalate();
        staff = Staff::Threaten;
        reactionTime = .65f + .5f*variation;
        closeRange = distance < 2.2f;
    }
    void defuse() {
        if (staff == Staff::Threaten || staff == Staff::Hesitate) staff = Staff::Defuse;
    }
    void noticeOutfit(bool hat, bool shades) {
        if (masked || !suspectRecognized) return;
        if ((!hat && clothing == "Suspect wearing a hat") || (!shades && clothing == "Suspect wearing shades")) {
            suspectRecognized = false;
            clothing.clear();
        }
    }
    int takeCash() { return takeCash(registerAmount); }
    int takeBackRoom() { return takeBackRoom(config.backRoomLoot); }
    int takeCash(int amount) { return collect(amount,till); }
    int takeBackRoom(int amount) { return collect(amount,desk); }
    bool bag(int retail, Goods& goods, Kind k=Kind::Mixed) {
        if (!active() || outside || !config.hasValuables || baggedValuables || !goods.take(retail,k)) return false;
        baggedValuables = retail;
        return true;
    }
    void exit() {
        if (!active() || outside) return;
        outside = true;
        if (!loud && !cashTake && !baggedValuables) { *this = {}; return; }
        if (!loud) {
            alarm();
            if (!loud) remaining = 60.f + 30.f*variation;
        }
    }
    bool tick(float dt) {
        if (footageDestroyed) { suspectRecognized = masked = false; clothing.clear(); }
        if (!active() || dt <= 0) return false;
        if (!outside && (staff == Staff::Threaten || staff == Staff::Hesitate) && (reactionTime -= dt) <= 0) {
            if (staff == Staff::Hesitate || response == Response::Comply) staff = Staff::HandOver;
            else if (response == Response::Hesitate) { staff = Staff::Hesitate; reactionTime += 1.6f; }
            else if (response == Response::Flee) staff = Staff::Flee;
            else staff = closeRange ? Staff::Rush : Staff::Draw;
        }
        if (remaining < 0 || (remaining -= dt) > 0) return false;
        dispatched = true;
        return true;
    }
    std::string description() const {
        std::string out = !suspectRecognized || footageDestroyed ? "No suspect description" :
                          masked ? "Masked suspect" : clothing;
        if (weaponSpotted) out += " / armed";
        if (vehicleRecognized) out += " / " + vehicle;
        return out;
    }
private:
    bool closeRange = false;
    int collect(int amount, bool& taken) {
        if (!active() || outside || taken || amount <= 0 || amount > std::numeric_limits<int>::max()-cashTake) return 0;
        taken = true; cashTake += amount;
        return amount;
    }
};
}
