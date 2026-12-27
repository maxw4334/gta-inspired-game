// Finding the way: a destination picked on the big map (or the current job's), the road route to it on both maps, and
// a panel with the next turn while driving.
#include "game/game.h"
#include "render/ui.h"
#include <sstream>
#include <algorithm>

namespace {
const vec3 ROUTE(1.f, 0.42f, 0.78f);

void strip(vec2 a, vec2 b, float half, vec4 col) {
    vec2 d = b - a; float len = glm::length(d);
    if (len < 0.3f) return;
    vec2 n = vec2(-d.y, d.x) * (half / len);
    ui::triangle(a + n, b + n, b - n, col); ui::triangle(a + n, b - n, a - n, col);
}
// The part of a segment inside a circle about the origin; false if none is.
bool clipToCircle(vec2& a, vec2& b, float r) {
    vec2 d = b - a; float A = glm::dot(d, d), B = glm::dot(a, d), C = glm::dot(a, a) - r * r;
    if (A < 1e-6f) return C < 0;
    float disc = B * B - A * C;
    if (disc <= 0) return false;
    float q = std::sqrt(disc), t0 = std::max(0.f, (-B - q) / A), t1 = std::min(1.f, (-B + q) / A);
    if (t0 >= t1) return false;
    vec2 o = a; a = o + d * t0; b = o + d * t1;
    return true;
}
std::string howFar(float m) {
    char buf[32]; float ft = m * 3.28084f;
    if (ft < 1000.f) snprintf(buf, sizeof buf, "%d ft", std::max(0, (int)std::lround(ft / 10.f) * 10));
    else snprintf(buf, sizeof buf, "%.1f mi", m / 1609.34f);
    return buf;
}
}

// Where to: what the player picked, or else where the job wants them.
bool Game::navTarget(vec2& to) const {
    if (nav.picked) { to = nav.dest; return true; }
    if (!mission.active) return false;
    if (mission.markerOn) { to = vec2(mission.marker.x, mission.marker.z); return true; }
    if (mission.stage == 0) { const vec3& p = world.data.landmarks[mission.place].pos; to = vec2(p.x, p.z); return true; }
    return false;
}

void Game::setDestination(vec2 at) {
    if (nav.picked && glm::length(nav.dest - at) < 45.f) { nav.picked = false; nav.path.clear(); nav.fresh(); showToast("Destination cleared", 2.f); return; } // the same place again
    std::string name = "Destination set";
    float best = 45.f;
    for (auto& l : world.data.landmarks) { float d = glm::length(vec2(l.pos.x, l.pos.z) - at); if (d < best) { best = d; nav.dest = vec2(l.pos.x, l.pos.z); name = "Going to " + l.name; } }
    if (best >= 45.f) nav.dest = at;
    nav.picked = true; nav.timer = 0; nav.fresh();
    showToast(name, 2.5f);
}

// The road route from where the player is, leaving their road by whichever end is the shorter way round.
void Game::planRoute(vec2 from, vec2 to) {
    const auto& N = world.data.nodes; const auto& E = world.data.edges;
    auto nearest = [&](vec2 p, vec2& q) {
        int e = -1; float best = 1e30f;
        for (size_t i = 0; i < E.size(); i++) {
            vec2 a = N[E[i].a].pos, ab = N[E[i].b].pos - a, c = a + ab * clampf(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
            float d = glm::length(c - p); if (d < best) { best = d; e = (int)i; q = c; }
        }
        return e;
    };
    nav.path.clear(); nav.turns.clear(); nav.at = 0;
    vec2 q(0), g(0); int e = nearest(from, q), ge = nearest(to, g);
    if (e < 0) return;
    auto length = [](vec2 s, const std::vector<vec2>& p) { float l = 0; for (vec2 v : p) { l += glm::length(v - s); s = v; } return l; };
    std::vector<vec2> best;
    if (e == ge) best = {g};
    else {
        float bestLen = 1e30f;
        for (int end : {E[e].a, E[e].b}) {
            std::vector<vec2> r = findRoute(N[end].pos, to);
            if (r.empty()) continue;
            if (glm::length(r[0] - N[end].pos) > 1.f) r.insert(r.begin(), N[end].pos);
            float l = length(q, r);
            if (current && glm::dot(N[end].pos - q, vec2(current->forward().x, current->forward().z)) < 0) l += 160.f; // rather not turn round
            if (l < bestLen) { bestLen = l; best = std::move(r); }
        }
    }
    if (best.empty()) return;
    nav.path.push_back(q);
    for (vec2 v : best) if (glm::length(v - nav.path.back()) > 0.5f) nav.path.push_back(v);
    findTurns();
}

void Game::findTurns() {
    // turns: where the way bends at a junction; a bend in a road with no other way to go is not one
    nav.turns.assign(nav.path.size(), 0);
    for (size_t i = 1; i + 1 < nav.path.size(); i++) {
        int n = nearestNode(nav.path[i]);
        if (n < 0 || world.data.nodeEdges[n].size() < 3) continue;
        vec2 a = glm::normalize(nav.path[i] - nav.path[i - 1]), b = glm::normalize(nav.path[i + 1] - nav.path[i]);
        float right = a.x * b.y - a.y * b.x, ang = std::atan2(right, glm::dot(a, b)); // x east, y south: + is to the right
        float k = std::fabs(ang); int s = ang > 0 ? 1 : -1;
        nav.turns[i] = k < 0.38f ? 0 : k < 0.85f ? s : k < 2.6f ? 2 * s : 3 * s; // keep, turn, turn round
    }
}

// Is the car pointing back along the route?
bool Game::wrongWay() const {
    if (!current || nav.at + 1 >= nav.path.size()) return false;
    vec2 first = nav.path[nav.at + 1] - nav.here; float l = glm::length(first);
    return l > 12.f && glm::dot(first / l, vec2(current->forward().x, current->forward().z)) < -0.6f;
}

void Game::updateNav(float dt) {
    if (input->consoleOpen) {
        showToast("> " + input->consoleLine + "_", 1.f);
    } else if (!input->consoleCommand.empty()) {
        std::istringstream line(input->consoleCommand);
        input->consoleCommand.clear();
        std::string cmd, extra;
        line >> cmd;
        if (cmd == "traffic" && !(line >> extra)) {
            int drivers = 0, stopped = 0, indicating = 0;
            for (const auto& e : vehicles) {
                if (!e.ai || !e.ai->enabled || !e.v || e.v.get() == current) continue;
                ++drivers;
                if (e.v->speed() < 0.5f) ++stopped;
                if (e.v->signal != 0) ++indicating;
            }
            showToast("AI " + std::to_string(drivers) + "  stopped " + std::to_string(stopped) +
                      "  signaling " + std::to_string(indicating), 4.f);
        } else if (cmd == "brake") {
            float factor = 1.f;
            if (!current) showToast("Get in a vehicle first");
            else if (!(line >> factor) || !(factor >= 0.5f && factor <= 2.f) || (line >> extra))
                showToast("Use brake 0.5 to 2.0 (1 resets)");
            else {
                current->consoleBrakeScale = factor;
                char msg[64];
                snprintf(msg, sizeof msg, "Brake grip x%.4g", factor);
                showToast(msg);
            }
        } else showToast("traffic | brake 0.5 to 2 (1 resets)", 4.f);
    }
    if (static const char* seq = getenv("BK_NAV_SEQ"); seq) { // debug: "t,x,z;t,x,z": pick these places at these times
        float t, x, z; int used;
        if (sscanf(seq, "%f,%f,%f%n", &t, &x, &z, &used) == 3 && gameTime > t) { LOGI("NAV pick %.0f,%.0f", x, z); setDestination({x, z}); seq += used; if (*seq == ';') seq++; }
    }
    vec3 p3 = current ? current->position() : player.position(); vec2 p(p3.x, p3.z), to;
    if (racing()) { raceNav(); return; }
    if (!navTarget(to)) { nav.path.clear(); return; }
    if (nav.picked && glm::length(to - p) < 22.f) { nav.picked = false; nav.path.clear(); nav.fresh(); showToast("You have arrived", 2.5f); return; }
    nav.timer -= dt;
    // along the route: which leg are we on, and how far off it
    float off = 1e30f; size_t leg = nav.at;
    for (size_t i = nav.at; i + 1 < nav.path.size() && i < nav.at + 4; i++) {
        vec2 a = nav.path[i], ab = nav.path[i + 1] - a; float t = clampf(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.f, 1.f);
        float d = glm::length(a + ab * t - p); if (d < off - 0.5f) { off = d; leg = i; nav.here = a + ab * t; }
    }
    nav.at = leg;
    bool moved = glm::length(to - nav.plannedTo) > 15.f, lost = nav.path.size() < 2 || off > 28.f;
    if (nav.timer <= 0 && (moved || lost)) { if (moved) nav.fresh(); nav.plannedTo = to; planRoute(p, to); nav.here = nav.path.empty() ? p : nav.path[0]; nav.timer = 1.f; }
    if (!current || wrongWay()) return; // the panel says to turn round: the turn ahead is not the next thing to do
    // a chime for each turn, from the side it goes to: once in good time for the speed, once just before it
    float d = 0; vec2 from = nav.here;
    for (size_t i = nav.at + 1; i < nav.path.size(); i++) {
        d += glm::length(nav.path[i] - from); from = nav.path[i];
        int turn = nav.turns[i]; if (!turn) continue;
        if (glm::length(from - nav.warnedAt) > 1.f || turn != nav.warnedTurn) { nav.warnedAt = from; nav.warnedTurn = turn; nav.warned = 0; }
        float v = current->speed(); int due = d < 14.f + v * 1.6f ? 2 : d < 40.f + v * 6.f ? 1 : 0;
        if (due > nav.warned) { nav.warned = due; if (audioOk) audio.playUI(Sfx::Chime, due == 2 ? 1.f : 0.7f, due == 2 ? 1.12f : 1.f, turn > 0 ? 0.45f : -0.45f); if (getenv("BK_NAV")) LOGI("NAV chime %d turn %d in %.0f m", due, turn, d); }
        break;
    }
}

// The route on a map. place: from the world to the screen; r > 0: a round map about c.
void Game::drawRoute(const std::function<vec2(vec2)>& place, vec2 c, float r, float width) const {
    // Shared by the rotating minimap and full map, even without GPS.
    // Ring = maximum range. Colour comes from the actual occlusion test.
    const auto& reports = traffic.reports;
    auto ring = [&](vec3 pos, float range, bool sees) {
        vec2 center = place(vec2(pos.x, pos.z));
        float radius = glm::length(place(vec2(pos.x+range, pos.z))-center);
        if (r > 0 && glm::length(center-c) > r+radius) return;
        vec4 color = sees ? vec4(1,0.2f,0.18f,0.95f) : vec4(0.12f,0.74f,1,0.75f);
        vec2 prev = center + vec2(radius,0);
        for (int i=1; i<=32; ++i) {
            float angle = i * (2.f*PI/32.f);
            vec2 next = center + radius*vec2(std::cos(angle),std::sin(angle));
            vec2 a = prev-c, b = next-c;
            if (r <= 0 || clipToCircle(a,b,r)) strip(a+c,b+c,(sees ? 1.45f : 0.95f)*ui::scale(),color);
            prev = next;
        }
        if (r <= 0) ui::circle(center.x,center.y,3*ui::scale(),color);
    };
    for (auto& u : units) if (u.car && u.inCar>0) {
        auto id = u.car->bodyId().GetIndexAndSequenceNumber();
        ring(u.car->position(),dispatch::cruiser,
             std::find(reports.seeingCars.begin(),reports.seeingCars.end(),id)!=reports.seeingCars.end());
    }
    for (auto& p : peds.peds) {
        if (p.cop && p.alive() && p.state != Ped::Down) ring(p.pos,dispatch::foot,p.seenTimer>0);
        if (reports.caller && p.id == reports.caller) {
            vec2 at = place(vec2(p.pos.x,p.pos.z));
            if (r <= 0 || glm::length(at-c) < r-8*ui::scale())
                ui::circle(at.x,at.y,7*ui::scale(),vec4(1,0.7f,0.1f,1));
        }
    }
    if (nav.path.size() < 2) return;
    for (int pass = 0; pass < 2; pass++) {
        float half = width * (pass ? 0.5f : 0.5f) + (pass ? 0.f : 1.5f * ui::scale()); vec4 col = pass ? vec4(ROUTE, 1.f) : vec4(0.10f, 0.02f, 0.10f, 0.55f);
        vec2 from = nav.here;
        for (size_t i = nav.at + 1; i < nav.path.size(); i++) {
            vec2 a = place(from) - c, b = place(nav.path[i]) - c; from = nav.path[i];
            if (r > 0 && !clipToCircle(a, b, r)) continue;
            strip(a + c, b + c, half, col);
            if (r <= 0 || glm::length(b) < r - half) ui::circle(b.x + c.x, b.y + c.y, half, col);
        }
    }
}

// The next turn and how far to it.
void Game::drawTurnPanel(float x, float y, float w) const {
    if (!current || nav.at + 1 >= nav.path.size()) return;
    float s = ui::scale(), d = 0; int turn = 0; vec2 from = nav.here;
    for (size_t i = nav.at + 1; i < nav.path.size(); i++) { d += glm::length(nav.path[i] - from); from = nav.path[i]; if (nav.turns[i]) { turn = nav.turns[i]; break; } }
    const char* say = turn == 0 ? racing() ? "Finish" : "Arrive" : std::abs(turn) == 1 ? (turn > 0 ? "Keep right" : "Keep left") : std::abs(turn) == 2 ? (turn > 0 ? "Turn right" : "Turn left") : "Turn around";
    if (turn && d > 420.f) { say = "Straight on"; turn = 0; }
    if (wrongWay()) { say = "Turn around"; turn = 3; }
    float h = 62 * s, box = h;
    ui::rect(x, y, w - box, h, vec4(0.05f, 0.05f, 0.13f, 0.86f));
    ui::rect(x + w - box, y, box, h, vec4(ROUTE, 0.95f));
    ui::text(x + 14 * s, y + 11 * s, say, 20 * s, vec4(1, 1, 1, 1));
    ui::text(x + 14 * s, y + 37 * s, howFar(d).c_str(), 16 * s, vec4(0.85f, 0.87f, 1.f, 1));
    // the arrow: a stem, a bend, a head
    vec2 c(x + w - box * 0.5f, y + h * 0.5f); float u = h * 0.30f, t = h * 0.055f; vec4 ink(0.07f, 0.04f, 0.12f, 1);
    float a = std::abs(turn) == 1 ? 0.7f : std::abs(turn) == 2 ? PI * 0.5f : std::abs(turn) == 3 ? PI : 0.f; if (turn < 0) a = -a;
    vec2 mid = c + vec2(std::abs(turn) >= 2 ? -0.45f * u * (turn > 0 ? 1.f : -1.f) : 0.f, turn ? -0.1f * u : -0.3f * u), dir(std::sin(a), -std::cos(a));
    if (std::abs(turn) == 3) { vec2 over = mid + vec2((turn > 0 ? 1.f : -1.f) * 0.9f * u, 0); strip(vec2(mid.x, c.y + u), mid, t, ink); strip(mid, over, t, ink); ui::circle(mid.x, mid.y, t, ink); mid = over; }
    else { strip(vec2(mid.x, c.y + u), mid, t, ink); ui::circle(mid.x, mid.y, t, ink); }
    vec2 tip = mid + dir * u * 0.95f, n(-dir.y, dir.x);
    strip(mid, tip - dir * u * 0.4f, t, ink);
    ui::triangle(tip, tip - dir * u * 0.55f + n * u * 0.42f, tip - dir * u * 0.55f - n * u * 0.42f, ink);
}

// The big map: a pointer moved by the right stick, or a click or a tap, picks where to go.
void Game::updateMapPointer(float dt) {
    vec2 sc = ui::screen(); float size = std::min(sc.x, sc.y) * 0.9f; vec2 o((sc.x - size) * 0.5f, (sc.y - size) * 0.5f);
    Actions& a = input->a;
    vec2 look = a.lookStick;
    if (glm::length(look) > 0.12f) { nav.pointer = glm::clamp(nav.pointer + vec2(look.x, look.y) * (glm::length(look) * dt * 0.55f), vec2(0), vec2(1)); nav.pointing = true; }
    bool pick = nav.pointing && input->lastDevice == InputDevice::Gamepad && a.confirm;
    if (a.pointerPressed && size > 1) {
        vec2 p = (a.pointerPos - o) / size;
        if (p.x >= 0 && p.y >= 0 && p.x <= 1 && p.y <= 1) { nav.pointer = p; pick = true; }
        else if (input->lastDevice == InputDevice::Touch) showMap = false; // a tap beside the map closes it
    }
    if (pick) setDestination(nav.pointer * (2 * WORLD_HALF) - WORLD_HALF);
    a.lookStick = vec2(0); a.lookDelta = vec2(0); a.jumpPressed = a.firePressed = a.fire = false;
}
