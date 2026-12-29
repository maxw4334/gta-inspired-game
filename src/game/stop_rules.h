#pragma once


namespace stop_rules {
struct Enforcement {
    float extremeMph = 105, sustainedSeconds = 4, speedChance = 0.12f;
    float redMph = 65, redChance = 0.04f, retrySeconds = 60;
    // One decision per sustained burst. Rearm only after leaving extreme speed.
    bool burst(float mph, float dt, float& elapsed) const {
        if (mph < extremeMph - 5) elapsed = 0;
        if (mph < extremeMph || elapsed >= sustainedSeconds) return false;
        elapsed += dt;
        return elapsed >= sustainedSeconds;
    }
};
template<class Json>
inline Enforcement parseEnforcement(const Json& root) {
    Enforcement e;
    if (!root.is_object() || !root.contains("trafficStops")) return e;
    const auto& rules = root["trafficStops"];
    auto read = [&](const char* key, float& dest, float lo, float hi) {
        if (!rules.contains(key) || !rules[key].is_number()) return;
        float v = rules[key].template get<float>();
        if (v >= lo && v <= hi) dest = v;
    };
    read("extremeMph", e.extremeMph, 30, 300);
    read("sustainedSeconds", e.sustainedSeconds, 0.5f, 60);
    read("speedChance", e.speedChance, 0, 1);
    read("redMph", e.redMph, 0, 300);
    read("redChance", e.redChance, 0, 1);
    read("retrySeconds", e.retrySeconds, 1, 600);
    return e;
}
enum class Result { Wait, Approach, Release, Fled, Ticket };
constexpr float ticketSeconds = 2.6f;

// The patrol might be stuck behind a queue or on the other side of a barrier.
// Its failure to arrive must never count as evasion by a stationary driver.
inline Result pullOver(float dt, float speed, float distance, bool driving,
                       float elapsed, bool patrolReady, float& still, float& running) {
    if (speed < 1.f) {
        still += dt;
        if (still >= 0.8f && distance < 17.f && patrolReady) return Result::Approach;
        return still >= 18.f ? Result::Release : Result::Wait;
    }
    still = 0;
    running += dt * (speed > 17.f ? 1.f : speed > 9.f ? 0.45f : 0.1f);
    if (running > 11.f || distance > 130.f || (!driving && distance > 40.f && elapsed > 3.f))
        return Result::Fled;
    return Result::Wait;
}

inline Result approach(float dt, float speed, float distance, bool driving,
                       float elapsed, bool atDoor, float& contact) {
    if ((driving && speed > 4.f) || (speed >= 1.f && distance > 32.f)) return Result::Fled;
    contact = atDoor && speed < 1.f ? contact + dt : 0.f;
    if (contact >= ticketSeconds) return Result::Ticket;
    if (elapsed >= 25.f && contact == 0.f) return Result::Release;
    return Result::Wait;
}
}
