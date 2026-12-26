#pragma once

namespace stop_rules {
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
