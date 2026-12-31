// What stealing a car looks and feels like (the locks, the alarm and what comes of it are in car_security.h and
// game_shops.cpp), the card held up while driving, and the camera that takes over while the car drives itself.
#include "game/car_damage.h"
#include "game/game.h"
#include "render/ui.h"
#include <algorithm>
#include <cstring>

int carPrice(const std::string&);

namespace {
constexpr float SPREAD = 1.05f; // radians each way that an arc covers
vec2 onArc(vec2 c, float r, float k) { const float a = k * SPREAD; return c + vec2(std::sin(a), -std::cos(a)) * r; }
void arc(vec2 c, float r0, float r1, float from, float to, vec4 col) {
    from = clampf(from, -1.f, 1.f); to = clampf(to, -1.f, 1.f);
    const int n = std::max(1, (int)std::ceil((to - from) * 16.f));
    for (int i = 0; i < n; i++) {
        const float a = lerpf(from, to, i / (float)n), b = lerpf(from, to, (i + 1) / (float)n);
        ui::triangle(onArc(c, r0, a), onArc(c, r1, a), onArc(c, r1, b), col); ui::triangle(onArc(c, r0, a), onArc(c, r1, b), onArc(c, r0, b), col);
    }
}
}

Vehicle* Game::carById(uint32_t id) {
    for (auto& e : vehicles) if (e.v->bodyId().GetIndexAndSequenceNumber() == id) return e.v.get();
    return nullptr;
}

// How much of this frame counts toward the lock or the ignition: all of it with the needle in the green, none well outside it.
// Moves the needles, and takes the sticks, the mouse and the thumbs for itself.
// LOCK_GAME (game.h) is off: hands do the work by themselves, and nothing has to be kept in the green.
float Game::workHands(float dt, bool cabin, bool premium) {
    Actions& a = input->a; auto& h = hands;
    const uint32_t id = traffic.security.attempt.id; const int stage = cabin ? 2 : 1;
    if (h.id != id || h.stage != stage) { h = {}; h.id = id; h.stage = stage; h.seed = (float)(id * 2654435761u >> 22) * 0.0061f; h.needle[0] = h.needle[1] = -0.8f; }
    h.age += dt; h.arcs = cabin ? 2 : 1; h.half = premium ? 0.15f : cabin ? 0.19f : 0.20f;
    const bool keys = input->lastDevice == InputDevice::KeyboardMouse, pad = input->lastDevice == InputDevice::Gamepad;
    const float drift = cabin ? premium ? 0.85f : 0.65f : 0.55f;
    static const char* debug = getenv("BK_THEFT"); const float skill = debug ? (float)atof(debug + 1) : 0.f; // debug: how well the needles are kept there by themselves
    float good = 1.f; h.in = 0;
    if (!LOCK_GAME) for (int i = 0; i < 2; i++) h.needle[i] = 0.35f * std::sin(h.age * 2.3f + h.seed + i * 1.7f); // what the pose is moved by
    else for (int i = 0; i < h.arcs; i++) {
        const float t = h.age * drift + h.seed + i * 2.1f;
        h.sweet[i] = 0.50f * std::sin(t) + 0.22f * std::sin(t * 2.3f + 1.f + h.seed);
        const bool right = !cabin || i == 1; float& n = h.needle[i];
        if (right) { if (pad) n += (a.lookStick.x - n) * expDecay(14.f, dt); else n += a.lookDelta.x * 3.4f; }
        if (right && !cabin && keys) n += a.steer * 1.25f * dt;
        if (!right) { if (keys) n += a.steer * 1.25f * dt; else n += (a.steer - n) * expDecay(14.f, dt); }
        if (debug) n += (lerpf(-0.8f, h.sweet[i], skill) - n) * expDecay(8.f, dt);
        n = clampf(n, -1.f, 1.f);
        const float q = 1.f - smoothstepf(h.half, h.half + 0.14f, std::fabs(n - h.sweet[i]));
        if (q > 0.5f) h.in |= 1 << i;
        good *= cabin ? 0.5f + 0.5f * q : q; if (cabin && q < 0.05f) good = 0;
    }
    h.good += (good - h.good) * expDecay(10.f, dt);
    if (LOCK_GAME) { a.lookDelta = vec2(0); a.lookStick = vec2(0); } // otherwise free to look round
    if ((h.tick -= dt) <= 0) { // felt and heard: a fine tick while it bites, a dull scrape while it does not
        h.tick = good > 0.5f ? 0.16f : 0.42f;
        const vec3 at = cabin && current ? current->position() + vec3(0, 0.3f, 0) : player.position() + vec3(0, 1.f, 0);
        if (good > 0.5f) input->rumble(0.f, 0.16f, 50);
        if (audioOk) audio.play(Sfx::Click, at, good > 0.5f ? 0.30f : 0.12f, (good > 0.5f ? cabin ? 1.7f : 1.25f : 0.6f) + 0.08f * std::sin(h.age * 31.f));
        if (cabin && current && good > 0.5f && ((int)(h.age * 6.f) % 4) == 0) effects.shards(vec3(current->bodyMatrix(1.f) * vec4(current->def.seat + vec3(0, 0.22f, 0.40f), 1)), current->velocity(), vec3(0, 0.4f, -0.3f), 3, vec3(1.f, 0.85f, 0.45f), 0.006f);
    }
    return good * (cabin ? premium ? 0.95f : 0.55f : 0.45f); // the rules count about two seconds of quiet work: this makes it nearer five
}

// Walks the player round to the door first. True once they stand there.
bool Game::stepToDoor(float dt, Vehicle& v) {
    auto& w = doorWalk; Actions& a = input->a; const uint32_t id = v.bodyId().GetIndexAndSequenceNumber();
    if (w.id != id) {
        w = {}; w.id = id; w.side = doorSide(v);
        if (w.side < 0) w.side = 0, w.there = true; // no room at either: from where they are
        const SeatTransfer t = SeatTransfer::make(v, w.side, player.position(), player.yaw, true);
        w.points = t.points; for (int i = 0; i < t.points; i++) w.path[i] = t.path[i]; w.at = std::min(1, t.points - 1);
    }
    w.age += dt; a.sprint = a.jumpPressed = a.coverPressed = false; a.move = vec2(0);
    if (!w.there) {
        vec3 to = w.path[w.at] - player.position(); to.y = 0; const float d = glm::length(to); const bool last = w.at == w.points - 1;
        if (d < (last ? 0.16f : 0.45f)) { if (last) w.there = true; else w.at++; }
        else if (w.age > 4.f) w.there = true;
        else { const vec3 g = to / d * (last ? saturate(0.35f + d) : 1.f); const float s = std::sin(camYaw), c = std::cos(camYaw); a.move = vec2(s * g.z - c * g.x, s * g.x + c * g.z); }
        return false;
    }
    const vec3 in = v.rotation() * vec3(w.side ? 1.f : -1.f, 0, 0); // toward the car
    player.yaw += wrapAngle(std::atan2(in.x, in.z) - player.yaw) * expDecay(12.f, dt);
    return true;
}

// The side window goes in, on the side they stand.
void Game::smashDoorGlass(Vehicle& v) {
    std::vector<DamageEvent> ev; v.damage().smashWindow(doorWalk.id ? doorWalk.side : 0, ev); crashEvents(v, ev);
    input->rumble(0.7f, 0.5f, 140); peds.alarm(v.position(), 14.f);
}

// Hands, back and tool while they are at it on the pavement. `root` is where the body is drawn.
void Game::theftPose(HumanPose& p, const mat4& root) {
    const auto& lock = traffic.security.attempt; using Stage = theft::theftStage;
    if (!lock.active || current || !doorWalk.there || doorWalk.id != lock.id || (lock.stage != Stage::SlimJim && lock.stage != Stage::Smash)) return;
    Vehicle* v = carById(lock.id); if (!v) return;
    if (lock.stage == Stage::Smash) { p.punch = clampf(lock.progress(), 0.02f, 0.98f); p.punchArm = doorWalk.side ? 1 : 0; return; }
    const mat4 inv = glm::inverse(root); const vec3 fwd = v->forward(), up = v->rotation() * vec3(0, 1, 0), out = v->rotation() * vec3(doorWalk.side ? -1.f : 1.f, 0, 0);
    const float n = hands.needle[0], work = std::sin(hands.age * 7.f) * 0.018f * (0.4f + hands.good);
    const vec3 sill = v->doorHandle(doorWalk.side, alpha) + up * 0.13f + fwd * (0.30f + n * 0.09f) + out * 0.03f, grip = sill + up * (0.17f + work);
    const vec3 rest = v->doorHandle(doorWalk.side, alpha) + up * 0.30f - fwd * 0.12f + out * 0.03f; // flat on the glass
    const int busy = doorWalk.side ? 0 : 1; // the hand toward the bonnet
    p.stoop = std::max(p.stoop, 0.42f); p.crouch = std::max(p.crouch, 0.10f); p.lookYaw = 0.75f * std::sin(hands.age * 0.9f) * saturate(std::sin(hands.age * 0.45f) * 3.f - 1.6f); // a look over the shoulder now and then
    p.reach[busy] = vec3(inv * vec4(grip, 1)); p.reachK[busy] = 1; p.reach[1 - busy] = vec3(inv * vec4(rest, 1)); p.reachK[1 - busy] = 1;
    const vec3 lean = glm::normalize(up + fwd * n * 0.22f), side = glm::normalize(glm::cross(lean, out)); // a flat strip of steel, half of it down inside the door
    mat4 m(1.f); m[0] = vec4(side * 0.035f, 0); m[1] = vec4(lean * 0.56f, 0); m[2] = vec4(glm::normalize(glm::cross(side, lean)) * 0.004f, 0); m[3] = vec4(sill - lean * 0.06f, 1);
    InstanceData i = makeInstance(m, cam.pos); i.color = vec4(0.52f, 0.53f, 0.55f, 1); renderer->draw(cube, i);
}

// In the seat, both hands under the column.
void Game::hotwirePose(HumanPose& p) const {
    const auto& lock = traffic.security.attempt;
    if (!lock.active || lock.stage != theft::theftStage::Hotwire || transfer.remaining > 0) return;
    const float busy = std::sin(hands.age * 9.f) * 0.012f;
    p.lookYaw = 0; p.stoop = 0.5f;
    p.reach[0] = vec3(0.09f + hands.needle[0] * 0.03f, 0.20f + busy, 0.40f); p.reach[1] = vec3(-0.07f + hands.needle[1] * 0.03f, 0.22f - busy, 0.41f);
    p.reachK[0] = p.reachK[1] = 1;
}

void Game::drawTheft(float W, float H, float s) {
    const auto& lock = traffic.security.attempt; using Stage = theft::theftStage;
    if (!lock.active || garage.open || showMap || wastedTimer >= 0 || bustedTimer >= 0) return;
    const vec4 green(0.36f, 1.f, 0.56f, 1.f), amber(1.f, 0.74f, 0.30f, 1.f), white(1, 1, 1, 0.95f), soft(0.82f, 0.85f, 0.92f, 0.9f), dark(0.02f, 0.03f, 0.06f, 0.66f);
    const bool touch = input->lastDevice == InputDevice::Touch, pad = input->lastDevice == InputDevice::Gamepad;
    if (lock.stage == Stage::Door) {
        const char* what[2] = {"Slim Jim", "Smash Window"}; const char* how[2] = {"quiet, takes a moment", "fast, loud"};
        const float w = 320 * s, h = 74 * s, y = H * 0.66f;
        for (int i = 0; i < 2; i++) {
            const float x = W * 0.5f + (i ? 12 * s : -12 * s - w); const std::string key = buttonName(i ? "fire" : "enter");
            ui::rect(x, y, w, h, dark); ui::rect(x, y, 5 * s, h, i ? amber : green);
            ui::text(x + 20 * s, y + 13 * s, what[i], 22 * s, white); ui::text(x + 20 * s, y + 46 * s, how[i], 14 * s, soft);
            ui::text(x + w - 14 * s, y + 16 * s, key.c_str(), 17 * s, i ? amber : green, 2);
        }
        return;
    }
    if (lock.stage == Stage::Smash || (lock.stage == Stage::SlimJim && !doorWalk.there) || (lock.stage == Stage::Hotwire && transfer.remaining > 0) || hands.stage == 0) return;
    const bool cabin = lock.stage == Stage::Hotwire;
    drawHands(W, H, s, cabin ? lock.premium ? "Bypass the ignition" : "Hotwire" : "Slim Jim", lock.progress(), cabin);
}

// The arcs his hands are kept in the green of. cabin: one for each hand.
void Game::drawHands(float W, float H, float s, const char* title, float progress, bool cabin) {
    if (hands.stage == 0) return;
    const vec4 green(0.36f, 1.f, 0.56f, 1.f), amber(1.f, 0.74f, 0.30f, 1.f), white(1, 1, 1, 0.95f), soft(0.82f, 0.85f, 0.92f, 0.9f), dark(0.02f, 0.03f, 0.06f, 0.66f);
    const bool touch = input->lastDevice == InputDevice::Touch, pad = input->lastDevice == InputDevice::Gamepad;
    const float r = (touch ? 176.f : 150.f) * s, thick = 17 * s, y = H * (touch ? 0.70f : 0.76f);
    if (LOCK_GAME) for (int i = 0; i < hands.arcs; i++) {
        const vec2 c(W * 0.5f + (cabin ? (i ? 1.f : -1.f) * r * 1.12f : 0.f), y);
        const bool in = hands.in >> i & 1;
        arc(c, r - thick, r, -1, 1, dark);
        arc(c, r - thick, r, hands.sweet[i] - hands.half, hands.sweet[i] + hands.half, vec4(vec3(green), in ? 0.95f : 0.50f));
        const vec2 a = onArc(c, r - thick * 1.5f, hands.needle[i]), b = onArc(c, r + thick * 0.45f, hands.needle[i] - 0.022f), d = onArc(c, r + thick * 0.45f, hands.needle[i] + 0.022f);
        ui::triangle(a, b, d, in ? white : amber);
        if (cabin) ui::text(c.x, c.y - r * 0.62f, i ? pad ? "R" : touch ? "right thumb" : "Mouse" : pad ? "L" : touch ? "left thumb" : "A / D", (touch ? 15 : 20) * s, in ? green : soft, 1);
    }
    const float bw = 210 * s, by = y - r * (cabin ? 0.30f : 0.42f);
    ui::rect(W * 0.5f - bw * 0.5f, by, bw, 7 * s, dark); ui::rect(W * 0.5f - bw * 0.5f, by, bw * saturate(progress), 7 * s, green);
    ui::text(W * 0.5f, by - 30 * s, title, 19 * s, white, 1);
    if (!LOCK_GAME) return;
    const char* hint = cabin ? touch ? "Drag both thumbs to stay in the green" : "Keep both in the green" : touch ? "Drag to stay in the green" : pad ? "Right stick: stay in the green" : "Mouse or A / D: stay in the green";
    ui::text(W * 0.5f, by + 20 * s, hint, 14 * s, soft, 1);
}

// ---- the card of the car being driven, with the radio and Auto Drive on it: held up with the radio button

Vehicle* Game::cardCar() const {
    if (current) return current;
    for (auto& e : vehicles) if (e.v.get() == carCard.look) return carCard.look; // it may have been streamed out
    return nullptr;
}

void Game::updateCarCard(float dt) {
    Actions& a = input->a; auto& c = carCard; const bool touch = input->lastDevice == InputDevice::Touch;
    if (static const char* e = getenv("BK_THEFT"); e) { // debug: "s0.9" beside the nearest locked car, Slim Jim it with that much skill; "b" for the window
        static int step = 0; static float at = 2.f; const float t = (float)gameTime;
        if (step < 3 && t > at) {
            if (step == 0) { Vehicle* best = nullptr; float near_ = 300.f; const bool dear = strchr(e, 'p') != nullptr;
                for (auto& v : vehicles) if (float d = glm::length(v.v->position() - player.position()); v.slot >= 0 && !v.police && !v.ai && !v.stolen && !v.v->occupied && d < near_ && (carPrice(v.v->def.id) >= 14000) == dear && theft::level(v.slot, dear) != theft::Level::Open && doorSide(*v.v) >= 0) { near_ = d; best = v.v.get(); }
                if (!best) at = t + 0.5f; else { vec3 to = best->doorPosition(doorSide(*best)) - best->forward() * 1.2f; player.teleport(to, 0); camYaw = std::atan2(best->forward().x, best->forward().z) + (doorSide(*best) ? 0.9f : -0.9f); camPitch = -0.15f; step = 1; at = t + 1.f; LOGI("theft: %s at %.0f %.0f", best->def.id.c_str(), to.x, to.z); }
            } else { a.enterExitPressed = step == 1 || *e != 'b'; a.firePressed = step == 2 && *e == 'b'; step++; at = t + 1.f; }
        }
        static int was = -1; const auto& l = traffic.security.attempt; if ((int)l.stage != was) { was = (int)l.stage; LOGI("theft %.2f: stage %d loud %d premium %d in car %d stars %d", t, was, l.loud, l.premium, current != nullptr, wantedStars); }
    }
    if (static const char* e = getenv("BK_AUTO"); e && current && gameTime > 2.5) { // debug: "x,z,speed": sets the waypoint and lets it drive
        static bool set = false; float x = 0, z = 0; int tier = 2; sscanf(e, "%f,%f,%d", &x, &z, &tier);
        if (!set) { set = true; nav.picked = true; nav.dest = vec2(x, z); nav.fresh();
        }
        static int on = -1; static const bool block = getenv("BK_AUTO_PARKED") != nullptr; const auto& g = traffic.gpsDriver;
        static bool lined = getenv("BK_AUTO_KERB") != nullptr; if (!lined && set) { lined = true; DriverAI t; traffic.join(*current, t); if (t.edge >= 0) { const TrafficLane l = traffic.lane(t.edge, t.from, t.lane); const vec2 u = glm::normalize(l.b - l.a), q = l.a + u * clampf(glm::dot(vec2(current->position().x, current->position().z) - l.a, u), 2.f, glm::length(l.b - l.a) * 0.4f); current->place(vec3(q.x, world.data.heightAt(q.x, q.y) + 0.7f, q.y), std::atan2(u.x, u.y)); } } // debug: from the lane, not from wherever the test put him
        if (static float say = 0; traffic.autoDrive.active && (say += dt) > 0.5f) { say = 0; LOGI("auto  %.1f: c%.2f %.0f,%.0f v %.1f limit %.1f thr %.2f brk %.2f steer %.2f skirt %.1f/%.1f blocked %.1f wait %d back %.1f held %.0f,%.0f edge %d", gameTime, current->condition(), current->position().x, current->position().z, current->forwardSpeed(), g.limit, a.throttle, a.brake, a.steer, g.skirt, g.skirtTo, g.blocked, g.waiting, g.backing, g.heldAt.x, g.heldAt.y, g.edge); }
        if (block && traffic.autoDrive.active && g.edge >= 0 && g.edge != on) { // debug: somebody has left a car in his lane on every road
            on = g.edge; const TrafficLane l = traffic.lane(g.edge, g.from, g.lane); const vec2 d = l.b - l.a; const float len = glm::length(d), at = glm::dot(vec2(current->position().x, current->position().z) - l.a, d / std::max(len, 1.f)) + 45.f;
            if (at < len - 22.f) { const vec2 u = d / len, q = l.a + u * at; const vec3 p(q.x, world.data.heightAt(q.x, q.y) + 0.8f, q.y); spawnVehicle(*vehicleLib.get(on % 2 ? "van" : "sedan"), p, std::atan2(u.x, u.y), vec3(0.8f, 0.1f, 0.1f), -1); LOGI("auto: car left at %.1f %.1f", q.x, q.y); }
        }
        static float next = 3.f; if (gameTime > next) { if (next < 3.5f) traffic.autoDrive.start(tier); next += 1.f; LOGI("auto %.0f: active %d %s speed %.1f at %.0f %.0f shot %d condition %.2f", gameTime, traffic.autoDrive.active, traffic.autoDrive.reason.c_str(), current->speed(), current->position().x, current->position().z, cine.showing ? cine.shot : -1, current->condition()); }
    }
    if (static const char* e = getenv("BK_CARD"); e && gameTime > atof(e)) a.radioHeld = true, a.radioPressed |= !c.open && c.held <= 0; // debug: held up from this second on
    if (!current) { // standing beside one: the same card, without the radio and Auto Drive
        Vehicle* near_ = nearestEnterable(c.open ? 5.f : 4.2f); if (near_ && near_->speed() > 0.8f) near_ = nullptr;
        const bool may = near_ && !garage.open && !showMap && !paused && shopOpen < 0 && counterNear(player.position()) < 0 && heist.act.what == 0 && payday.act.what == 0 && !cover.on && !grapple.on && !aimingNow() &&
                         !swim.active && !traffic.security.attempt.active && transfer.remaining <= 0 && wastedTimer < 0 && bustedTimer < 0;
        c.car = nullptr; c.inCar = 0; if (may && (!c.open || near_ == c.look || !cardCar())) c.look = near_;
        c.show += ((c.open ? 1.f : 0.f) - c.show) * expDecay(16.f, dt); c.age += dt;
        if (!may) { c.open = false; c.held = 0; return; }
        if (touch) {
            if (a.pointerPressed) { const vec2 p = a.pointerPos; auto on = [&](const vec4& r) { return r.z > 0 && p.x > r.x && p.x < r.x + r.z && p.y > r.y && p.y < r.y + r.w; };
                if (c.open) { if (c.age > 0.3f) c.open = false; } else if (on(c.hint)) { c.open = true; c.age = 0; } }
        } else { c.held = a.radioHeld ? c.held + dt : 0; c.open = c.held > 0.25f; }
        return;
    }
    const bool can = current && !garage.open && !showMap && !traffic.security.attempt.active && transfer.remaining <= 0 && wastedTimer < 0 && bustedTimer < 0;
    c.show += ((c.open ? 1.f : 0.f) - c.show) * expDecay(16.f, dt);
    if (c.car != current) { c.car = current; c.inCar = 0; } c.inCar += traffic.security.attempt.active || transfer.remaining > 0 ? 0.f : dt;
    if (!can) { c.open = false; c.held = 0; return; }
    if (!c.told && c.inCar > 3.f && !wantedStars && !mission.active && !c.open && !nav.picked) { c.told = true; showToast(std::string("Hold ") + buttonName("radio") + " for vehicle details", 3.f); }
    if (nav.picked && !nav.wasPicked && !traffic.autoDrive.active && !wantedStars && !racing() && !c.told) { c.told = true; showToast(std::string("Hold ") + buttonName("radio") + " for car info / Auto Drive", 3.5f); }
    nav.wasPicked = nav.picked;
    // a short press is still the radio; it counts when the button is let go
    if (a.radioPressed && !c.open) { c.held = 1e-4f; a.radioPressed = false; }
    if (c.held > 0 && !c.open) {
        if (a.radioHeld) { c.held += dt; if (c.held > 0.25f) { c.open = true; c.age = 0; } }
        else { a.radioPressed = true; c.held = 0; }
    }
    if (!c.open) return;
    a.radioPressed = false; c.age += dt;
    int want = -1; auto& drive = traffic.autoDrive; bool toggle = false;
    if (touch) { // stays up until tapped away
        if (a.pointerPressed && c.age > 0.3f) {
            const vec2 p = a.pointerPos; auto on = [&](const vec4& r) { return p.x > r.x && p.x < r.x + r.z && p.y > r.y && p.y < r.y + r.w; };
            if (on(c.toggle)) toggle = true; else if (on(c.less)) want = drive.speed - 1; else if (on(c.more)) want = drive.speed + 1;
            else if (!on(c.all)) { c.open = false; c.held = 0; }
        }
    } else {
        if (!a.radioHeld) { c.open = false; c.held = 0; return; }
        toggle = a.resetVehiclePressed; a.resetVehiclePressed = false;
        if (a.weaponSlot >= 0 && a.weaponSlot < 3) { want = a.weaponSlot + 1; if (!drive.active) toggle = true; else if (want == drive.speed) want = -1, toggle = true; }
        if (a.signalLeft) want = drive.speed - 1; if (a.signalRight) want = drive.speed + 1;
        a.signalLeft = a.signalRight = false;
        if (drive.active && input->lastDevice == InputDevice::Gamepad) { // the triggers change the pace instead of ending it
            const int t = a.throttle > 0.5f ? 1 : a.brake > 0.5f ? -1 : 0; if (t && !c.trigger) want = drive.speed + t;
            c.trigger = t != 0; a.throttle = a.brake = 0;
        }
    }
    if (want > 0) { drive.speed = std::clamp(want, 1, 3); if (audioOk) audio.playUI(Sfx::Click, 0.35f); }
    if (!toggle) return;
    if (drive.active) drive.stop("Cancelled");
    else if (!nav.picked) showToast("Pick a destination on the map first", 2.f);
    else if (wantedStars) showToast("Not with the police after you", 2.f);
    else if (racing()) showToast("Not in a race", 2.f);
    else { drive.start(drive.speed); if (audioOk) audio.playUI(Sfx::Chime, 0.4f); }
}

void Game::drawCarCard(float W, float H, float s) {
    auto& c = carCard; Vehicle* const car = cardCar(); if (c.show < 0.03f || !car) return; const bool beside = !current;
    s = std::min(s, H / 610.f);
    const bool touch = input->lastDevice == InputDevice::Touch; const float k = c.show, w = 460 * s, h = (beside ? 396 : 578) * s, x = lerpf(-w, touch ? W * 0.5f - w * 0.5f : 60 * s, k), y = H * 0.5f - h * 0.5f, pad = 22 * s;
    const vec4 white(1, 1, 1, 0.96f * k), soft(0.70f, 0.75f, 0.85f, 0.95f * k), green(0.42f, 1.f, 0.58f, k), amber(1.f, 0.72f, 0.32f, k);
    c.all = vec4(x, y, w, h);
    ui::rect(x, y, w, h, vec4(0.025f, 0.035f, 0.065f, 0.86f * k)); ui::rect(x, y, w, 5 * s, vec4(1.f, 0.42f, 0.70f, k));
    const auto& stock = car->stock(); const auto id = car->bodyId().GetIndexAndSequenceNumber();
    bool eligible = false, locked = traffic.security.locked(id), fresh = false;
    for (auto& e : vehicles) if (e.v.get() == car) {
        eligible = !e.mission && !e.police && !car->wrecked && stock.colors.size() != 1 && !(mission.active && mission.car == car);
        fresh = beside && !car->kept && !e.stolen;
        if (fresh && !e.ai && e.slot >= 0 && !e.mission && !e.police) locked |= theft::level(e.slot, carPrice(stock.id) >= 14000) != theft::Level::Open;
    }
    const auto card = traffic.security.card(id, carPrice(stock.id), car->condition(), car->kept, eligible, stock.id);
    // how many it carries: a two seater, a cab with or without a back row, a family car, a people carrier
    const float roomy = car->def.size.z; const std::string& kind = stock.id; const std::string& form = car->def.body;
    const bool two = kind == "sports" || kind == "mid" || kind == "boxst" || kind == "dune" || form == "wedge" || form == "box" || kind == "pickup" || kind == "van", four = form == "coupe" || form == "pony" || form == "grand" || form == "micro" || kind == "muscle";
    const int seats_ = kind == "swat" ? 8 : form == "minivan" ? 7 : two ? 2 : four ? 4 : (kind == "suv" && roomy > 5.0f) ? 7 : 5;
    ui::text(x + pad, y + 24 * s, car->def.name.c_str(), 26 * s, white);
    char buf[48]; std::snprintf(buf, sizeof(buf), "%d%% condition", (int)std::lround(car->condition() * 100.f)); ui::text(x + pad, y + 58 * s, buf, 14 * s, soft);
    auto money_ = [&](int v) { if (v <= 0) return std::string("-"); return "$" + std::to_string(v); };
    const bool hot = card.tracker != "None";
    const auto& spec = car->def;
    const std::string driveType = spec.drive == "awd" ? (spec.locked ? "Locked AWD" : "AWD") :
                                  spec.drive == "rwd" ? "RWD" : "FWD";
    const std::string power = spec.ev ? "Electric" : spec.hybrid ? "Hybrid" : "Gas";
    const std::string capacity = std::to_string(seats_) + " seats";
    const std::pair<const char*, std::string> rows[] = {{"Access", fresh ? car->occupied ? "Somebody in it" : "Not yours" : card.access}, {"Security", card.security}, {"Tracker", card.tracker}, {"Sell value", hot && card.sellValue <= 0 ? "pull the tracker first" : money_(card.sellValue)}, {"Registration", money_(card.registrationCost)},
        {"Drivetrain", driveType + " / " + power}, {"Capacity", capacity},
        {spec.ev ? "Battery" : "Fuel", std::to_string((int)std::lround(car->fuel * 100)) + "%"},
        {beside ? "Doors" : "Ignition", beside && (car->doorOpen(0) > .05f || car->doorOpen(1) > .05f) ?
            "Open" : locked ? "Locked" : "Unlocked"}};
    float ry = y + 92 * s;
    for (int i = 0; i < 9; i++, ry += 32 * s) { ui::text(x + pad, ry, rows[i].first, 17 * s, soft); ui::text(x + w - pad, ry, rows[i].second.c_str(), 17 * s, i == 2 ? hot ? amber : green : i == 0 && card.access != "Personal" ? amber : white, 2); }
    if (beside) return;
    ui::rect(x + pad, ry + 2 * s, w - 2 * pad, 2 * s, vec4(1, 1, 1, 0.14f * k)); ry += 18 * s;
    ui::text(x + pad, ry, "Radio", 17 * s, soft); ui::text(x + w - pad, ry, g_settings.radioEnabled ? "On" : "Off", 17 * s, white, 2); ry += 40 * s;
    const auto& drive = traffic.autoDrive; const bool ready = drive.active || (nav.picked && !wantedStars && !racing());
    c.toggle = vec4(x + pad, ry, w - 2 * pad, 50 * s);
    ui::rect(c.toggle.x, c.toggle.y, c.toggle.z, c.toggle.w, drive.active ? vec4(0.16f, 0.55f, 0.32f, 0.9f * k) : vec4(1, 1, 1, (ready ? 0.14f : 0.06f) * k));
    ui::text(x + pad + 14 * s, ry + 16 * s, drive.active ? "Auto Drive on" : ready ? "Enable Auto Drive" : "Auto Drive needs a waypoint", 19 * s, ready ? white : soft);
    const bool gp = input->lastDevice == InputDevice::Gamepad;
    if (!touch) ui::text(x + w - pad - 14 * s, ry + 17 * s, gp ? "D-Pad Up" : "R", 16 * s, soft, 2);
    ry += 62 * s; const float bs = 44 * s;
    c.less = vec4(x + w - pad - bs * 4.2f, ry, bs, bs); c.more = vec4(x + w - pad - bs, ry, bs, bs);
    ui::text(x + pad, ry + 14 * s, "Speed", 17 * s, soft); if (!touch) ui::text(x + pad + 92 * s, ry + 15 * s, gp ? "LT / RT" : "1 2 3", 15 * s, soft);
    for (const vec4* b : {&c.less, &c.more}) { ui::rect(b->x, b->y, b->z, b->w, vec4(1, 1, 1, 0.12f * k)); ui::text(b->x + b->z * 0.5f, b->y + 11 * s, b == &c.less ? "-" : "+", 22 * s, white, 1); }
    for (int i = 0; i < 3; i++) ui::rect(c.less.x + bs * 1.22f + i * bs * 0.62f, ry + bs * 0.34f, bs * 0.5f, bs * 0.32f, i < drive.speed ? green : vec4(1, 1, 1, 0.16f * k));
}

// ---- the camera while the car drives itself: four places in turn, a black bar above and below

void Game::updateCine(float dt) {
    auto& c = cine; Actions& a = input->a; const bool driving = traffic.autoDrive.active && current && !garage.open && !showMap;
    if (driving && !c.driving) { c = {}; c.driving = c.on = true; c.side = 1.f; }
    if (!driving) c.driving = false;
    if (driving) {
        if (a.cameraPressed) { c.on = !c.on; a.cameraPressed = false; c.away = 0; }
        if (glm::length(a.lookDelta) > 0.004f || glm::length(a.lookStick) > 0.15f || a.lookBehind) c.away = 4.f; else c.away -= dt; // looking around: the usual view for a while
    }
    const bool show = driving && c.on && c.away <= 0;
    if (show && !c.showing) { c.shot = 3; c.left = 0; }
    c.showing = show;
    c.bars += ((show ? 1.f : 0.f) - c.bars) * expDecay(5.f, dt); if (c.bars < 0.004f) c.bars = 0;
    c.left -= dt;
}

// Where the picture is taken from. False if the usual camera is to be used.
bool Game::cineCamera(vec3& want, vec3& f, float& fov) {
    auto& c = cine; if (!c.showing || !current) return false;
    const mat4 m = current->bodyMatrix(alpha); const vec3 at = current->interpPosition(alpha), fwd = current->interpRotation(alpha) * vec3(0, 0, 1);
    const float hw = current->def.size.x * 0.5f, hl = current->def.size.z * 0.5f, spd = current->speed();
    auto world_ = [&](vec3 p) { return vec3(m * vec4(p, 1)); };
    for (int tries = 0; tries < 5; tries++) {
        const float gone = glm::length(at - c.spot);
        if (c.left <= 0 || (c.shot == 3 && ((gone > 42.f && glm::dot(at - c.spot, fwd) > 0) || c.hidden > 0.6f))) {
            c.shot = (c.shot + 1) & 3; c.hidden = 0; if (c.shot == 0) c.side = -c.side;
            c.left = c.shot == 3 ? 14.f : 6.5f;
            if (c.shot == 1 && current->condition() < 0.8f) { c.left = 0; continue; } // a crumpled bonnet stands in the way
            if (c.shot == 3) { // beside the road ahead, on the pavement side
                if (spd < 5.f) { c.left = 0; continue; }
                const vec3 flat = glm::normalize(vec3(fwd.x, 0, fwd.z)), right(-flat.z, 0, flat.x);
                c.spot = at + flat * (14.f + spd * 1.9f) + right * (hw + 3.4f);
                const RayHit g = physics.castRay(c.spot + vec3(0, 4, 0), vec3(0, -1, 0), 12.f, true); c.spot.y = (g.hit ? g.point.y : at.y - 0.6f) + 0.75f;
                const vec3 d = at + vec3(0, 0.4f, 0) - c.spot; const float l = glm::length(d);
                if (physics.castRay(c.spot, d / l, l, true).hit) { c.left = 0; continue; }
            }
        }
        break;
    }
    const float sx = c.side, floor_ = -current->def.size.y * 0.5f; vec3 look;
    switch (c.shot) {
    case 0: want = world_(vec3(sx * (hw + 1.10f), floor_ + 0.86f, -hl * 0.42f)); look = world_(vec3(sx * hw * 0.92f, floor_ + 0.72f, hl + 2.6f)); fov = 0.98f; break;         // past the front wheel
    case 1: want = world_(current->def.eye + vec3(-current->def.eye.x * 0.45f, 0.16f, 1.75f)); look = world_(current->def.eye + vec3(-current->def.eye.x * 0.25f, -0.10f, 0)); fov = 0.86f; break; // through the windscreen, at the driver
    case 2: want = world_(vec3(sx * (hw + 0.55f), floor_ + 1.05f, -hl - 3.0f)); look = world_(vec3(sx * 0.2f, floor_ + 0.95f, hl * 0.6f)); fov = 0.95f; break;                  // low behind a rear corner
    default: want = c.spot; look = at + vec3(0, 0.2f, 0); fov = clampf(2.f * std::atan(3.6f / std::max(glm::length(at - want), 1.f)), 0.30f, 0.95f); break;       // goes by the kerb
    }
    const vec3 from = c.shot == 3 ? want : at + vec3(0, 0.6f, 0), d = (c.shot == 3 ? at + vec3(0, 0.6f, 0) : want) - from; const float l = glm::length(d);
    const RayHit h = physics.castRay(from, d / l, l, true);
    if (c.shot == 3) c.hidden = h.hit ? c.hidden + frameDt : 0; else if (h.hit && h.fraction * l < l - 0.05f) want = from + d * std::max(0.25f, h.fraction - 0.12f / l);
    bool crowded = false;
    for (auto& e : vehicles) if (e.v.get() != current) { // traffic in the lens: on to the next view
        const vec3 q = glm::conjugate(e.v->rotation()) * (want - e.v->position()), s = e.v->def.size * 0.5f + vec3(0.6f);
        if (std::fabs(q.x) < s.x && std::fabs(q.y) < s.y && std::fabs(q.z) < s.z) { c.left = 0; break; }
        if (c.shot == 1) continue;
        // and one that fills the picture: across the line to our car, or so near and so far into view that it is all there is
        const vec3 o = e.v->position() - want, along = glm::normalize(at - want); const float r = glm::length(vec2(e.v->def.size.x, e.v->def.size.z)) * 0.5f, ahead = glm::dot(o, along), dist = glm::length(at - want);
        const bool between = ahead > 0 && ahead < dist - hl * 0.5f && glm::length(o - along * ahead) < e.v->def.size.x * 0.5f + 0.5f;
        const bool looms = c.shot != 3 && glm::dot(o, glm::normalize(look - want)) > 0 && glm::length(o) < r + 1.4f;
        crowded |= between || looms;
    }
    c.crowd = crowded ? c.crowd + frameDt : 0; if (c.crowd > 0.35f && c.left < (c.shot == 3 ? 12.6f : 5.1f)) { c.left = 0; c.crowd = 0; }
    const vec3 aim = glm::normalize(look - want);
    f = aim; return true;
}

void Game::drawCineBars(float W, float H) {
    if (cine.bars <= 0) return;
    const float h = H * 0.105f * cine.bars; ui::rect(0, 0, W, h, vec4(0, 0, 0, 1)); ui::rect(0, H - h, W, h, vec4(0, 0, 0, 1));
}
