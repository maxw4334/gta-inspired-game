// Finding the way: a destination picked on the big map (or the current job's), the road route to it on both maps, and
// a panel with the next turn while driving.
#include "game/game.h"
#include "builder/streets.h"
#include "game/map_icons.h"
#include "render/ui.h"
#include <sstream>
int carPrice(const std::string&);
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
    if (!traffic.autoDrive.active) traffic.autoDrive.reason.clear();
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
    if (traffic.autoDrive.active) traffic.autoDrive.joining = true;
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
        if (cmd == "drive") {
            int tier = -1;
            if (!(line >> tier) || tier < 0 || tier > 3 || (line >> extra)) showToast("drive 1, 2 or 3 / drive 0 to cancel");
            else if (!tier) traffic.autoDrive.stop("Cancelled");
            else if (!current || !nav.picked || wantedStars || racing()) showToast("Set a GPS destination while driving without heat");
            else { traffic.autoDrive.start(tier); showToast("Auto Drive " + std::to_string(tier)); }
        } else if (cmd == "traffic" && !(line >> extra)) {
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
    if (nav.picked && !traffic.autoDrive.active && (glm::length(to - p) < 22.f || traffic.autoDrive.reason == "Arrived")) { traffic.autoDrive.reason.clear(); nav.picked = false; nav.path.clear(); nav.fresh(); if (toastTimer<=0 || toast.rfind("Valet:",0)!=0) showToast("You have arrived", 2.5f); return; }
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
    const bool hunted = wantedStars > 0; // the rings say how far to get: of no use to anyone not being looked for
    auto ring = [&](vec3 pos, float range, bool sees) {
        vec2 center = place(vec2(pos.x, pos.z));
        float radius = glm::length(place(vec2(pos.x+range, pos.z))-center);
        if (r > 0 && glm::length(center-c) > r+radius) return;
        vec4 color = sees ? vec4(1,0.2f,0.18f,0.70f) : vec4(0.12f,0.74f,1,0.38f);
        vec2 prev = center + vec2(radius,0);
        for (int i=1; i<=32; ++i) {
            float angle = i * (2.f*PI/32.f);
            vec2 next = center + radius*vec2(std::cos(angle),std::sin(angle));
            vec2 a = prev-c, b = next-c;
            if (r <= 0 || clipToCircle(a,b,r)) strip(a+c,b+c,(sees ? 0.95f : 0.60f)*ui::scale(),color);
            prev = next;
        }
        if (r <= 0) ui::circle(center.x,center.y,3*ui::scale(),color);
    };
    for (auto& u : units) if (hunted && u.car && u.inCar>0) {
        auto id = u.car->bodyId().GetIndexAndSequenceNumber();
        ring(u.car->position(),dispatch::cruiser,
             std::find(reports.seeingCars.begin(),reports.seeingCars.end(),id)!=reports.seeingCars.end());
    }
    for (auto& p : peds.peds) {
        if (hunted && p.cop && p.alive() && p.state != Ped::Down) ring(p.pos,dispatch::foot,p.seenTimer>0);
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

// The next thing to do on the route: 0 arrive, 1..3 keep, turn, turn around (left is less than 0), 9 straight on; -99 when there is none.
int Game::nextTurn(float& d, float& all) const {
    d = all = 0; if (nav.at + 1 >= nav.path.size()) return -99;
    int turn = 0; bool found = false; vec2 from = nav.here;
    for (size_t i = nav.at + 1; i < nav.path.size(); i++) { all += glm::length(nav.path[i] - from); from = nav.path[i]; if (!found && nav.turns[i]) { turn = nav.turns[i]; d = all; found = true; } }
    if (!found) d = all;
    return current && wrongWay() ? 3 : found && d > 420.f ? 9 : turn;
}
// The street the next turn leads into, or the one being driven on when there is none to take. Empty: it has no name.
std::string Game::turnOnto(bool here) const {
    if (!streetNames) return ""; vec2 at; float y = (current ? current->position() : player.position()).y;
    if (here) { const vec3 p = current ? current->position() : player.position(); at = {p.x, p.z}; }
    else { size_t i = nav.at + 1; while (i < nav.path.size() && !nav.turns[i]) i++; if (i + 1 >= nav.path.size()) return ""; const vec2 d = nav.path[i + 1] - nav.path[i]; at = nav.path[i] + d * std::min(0.5f, 34.f / std::max(glm::length(d), 1.f)); y = std::max(world.data.heightAt(at.x, at.y), 1.8f); }
    struct Kept { vec2 at{1e9f}; const void* of = nullptr; std::string name; }; static Kept kept[2]; Kept& k = kept[here]; if (k.of == streetNames.get() && glm::length(k.at - at) < 4.f) return k.name; // it is asked every frame
    const auto* s = streetNames->nearest({at.x, y, at.y}, here ? 16.f : 20.f); k = {at, streetNames.get(), ""}; if (s) { k.name = s->root_name; if (!s->suffix.empty()) { static const char* const S[][2] = {{"Street", "St"}, {"Avenue", "Ave"}, {"Boulevard", "Blvd"}, {"Expressway", "Expy"}, {"Causeway", "Cswy"}, {"Drive", "Dr"}, {"Road", "Rd"}, {"Lane", "Ln"}, {"Court", "Ct"}, {"Highway", "Hwy"}, {"Place", "Pl"}}; const char* e = s->suffix.c_str(); for (auto& q : S) if (s->suffix == q[0]) e = q[1]; k.name += std::string(" ") + e; } } return k.name; // short: a narrow panel
}
// The next turn and how far to it.
void Game::drawTurnPanel(float x, float y, float w) const {
    if (!current || nav.at + 1 >= nav.path.size()) return;
    float s = ui::scale(), d = 0; int turn = 0; vec2 from = nav.here;
    for (size_t i = nav.at + 1; i < nav.path.size(); i++) { d += glm::length(nav.path[i] - from); from = nav.path[i]; if (nav.turns[i]) { turn = nav.turns[i]; break; } }
    const char* say = turn == 0 ? racing() ? "Finish" : "Arrive" : std::abs(turn) == 1 ? (turn > 0 ? "Keep right" : "Keep left") : std::abs(turn) == 2 ? (turn > 0 ? "Turn right" : "Turn left") : "Turn around";
    if (turn && d > 420.f) { say = "Straight on"; turn = 0; }
    if (wrongWay()) { say = "Turn around"; turn = 3; }
    float all = 0; { vec2 q = nav.here; for (size_t i = nav.at + 1; i < nav.path.size(); i++) { all += glm::length(nav.path[i] - q); q = nav.path[i]; } }
    float h = 62 * s, box = h;
    ui::rect(x, y, w - box, h, vec4(0.05f, 0.05f, 0.13f, 0.86f));
    ui::rect(x + w - box, y, box, h, vec4(ROUTE, 0.95f));
    const std::string onto = std::abs(turn) == 1 || std::abs(turn) == 2 ? turnOnto(false) : turn == 0 && d > 420.f ? turnOnto(true) : "", line = onto.empty() ? say : onto; /* the arrow beside it says which way */ const float room_ = w - box - 22 * s;
    ui::text(x + 14 * s, y + 11 * s, line.c_str(), 20 * s * std::min(1.f, room_ / std::max(1.f, ui::textWidth(line.c_str(), 20 * s))), vec4(1, 1, 1, 1));
    const std::string far_ = all > d + 30 ? howFar(d) + "  of " + howFar(all) : howFar(d); ui::text(x + 14 * s, y + 37 * s, far_.c_str(), 16 * s * std::min(1.f, (w - box - 22 * s) / std::max(1.f, ui::textWidth(far_.c_str(), 16 * s))), vec4(0.85f, 0.87f, 1.f, 1));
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

namespace {
using LT = LandmarkType;
struct Sort { const char* name; std::vector<LT> types; int workshops; }; // workshops: a bit for each kind of garage it takes in
const Sort SORTS[] = {
    {"Everything", {}, 0},
    {"Garages", {LT::Safehouse}, 0}, // somewhere to keep a car (Game::garageGroup)
    {"Mod shops", {LT::Garage}, 6},
    {"Drop-offs for cars", {LT::Garage}, 8},
    {"Car dealers", {LT::CarDealer}, 0},
    {"Guns", {LT::GunShop}, 0},
    {"Health", {LT::Hospital, LT::Pharmacy}, 0},
    {"Gas", {LT::GasStation}, 0},
    {"EV charging", {LT::GasStation, LT::Motel}, 0},
    {"$  Can be robbed", {LT::GasStation, LT::Payday, LT::Store, LT::Sneakers, electronicsCounter()}, 0},
    {"Hardware / Electronics", {electronicsCounter()}, 0},
    {"Food and drink", {LT::Store, LT::Burger, LT::Diner, LT::Bar}, 0},
    {"Clothes and style", {LT::Clothes, LT::Sneakers, LT::Hats, LT::Barber, LT::Tattoo}, 0},
    {"Police and fire", {LT::Police, LT::Fire}, 0},
    {"Places", {LT::Safehouse, LT::Nightclub, LT::Motel, LT::Bank, LT::Construction, LT::Docks, LT::Mansion, LT::Airstrip, LT::Payday}, 0},
    {"Respray and repair", {LT::Garage}, 1},
    {"Jobs", {}, 0},
    {"Fences", {LT::Bar}, 0},
    {"My cars", {}, 0}};
constexpr int SORT_N = (int)std::size(SORTS);
constexpr int OWNED = SORT_N-1, JOBS = SORT_N-3;
struct Tab { const char* name; std::vector<int> sorts; };
const Tab TABS[] = {{"All", {0}}, {"Personal", {1, OWNED}}, {"Missions", {JOBS, 14, 13}}, {"Auto & Garages", {SORT_N-4, 2, 7, 8, 4}}, {"Shops", {5, 6, 10, 11, 12}}, {"Underground", {SORT_N-2, 3, 9}}};
int tabOf(int sort) { for (int t = 0; t < (int)std::size(TABS); t++) for (int k : TABS[t].sorts) if (k == sort) return t; return 0; }
int nextSort(int sort, int by) { std::vector<int> all; for (auto& t : TABS) all.insert(all.end(), t.sorts.begin(), t.sorts.end()); const int n = (int)all.size(), i = int(std::find(all.begin(), all.end(), sort) - all.begin()); return all[(i + by + n) % n]; }
int valetCursor = 0; // alternating locate and deliver cells
uint32_t pendingValet = 0;
double confirmUntil = 0;
int valetPrice(const std::string& model) { return std::clamp(carPrice(model)/50,1,800); }
bool matchesSort(int index, const Landmark& l) {
    const Sort& c = SORTS[index];
    if (!index) return true;
    if (index == JOBS) return false; // people, not places: Game::mapPage
    if (index == OWNED - 1) return l.name.rfind("Fence - ", 0) == 0; // the fences have places of their own
    if (index == 2 && l.type == LT::Garage && l.garage == 0) return false; // those respray: a sort of their own
    if (index >= 1 && index <= 3) return (l.type == LT::Safehouse || (l.type == LT::Garage && l.garage == 4) ? 1 : l.type != LT::Garage ? 0 : l.garage == 3 ? 3 : 2) == index; // as Game::garageGroup
    return std::find(c.types.begin(), c.types.end(), l.type) != c.types.end() && (l.type != LT::Garage || (c.workshops >> l.garage & 1));
}
}
bool Game::onMap(const Landmark& l) const { return matchesSort(nav.sort, l); }
bool Game::jobsOnMap() const { return nav.sort == JOBS; }
// Where the big map and the list beside it are, and the places of the chosen sort, nearest first.
Game::MapPage Game::mapPage() const {
    MapPage m; const vec2 sc = ui::screen(); const float s = ui::scale();
    m.size = std::min(sc.x, sc.y) * 0.9f; m.y = (sc.y - m.size) * 0.5f; m.x = (sc.x - m.size) * 0.5f;
    if (m.x < 372 * s) m.x = std::max(10 * s, sc.x - m.size - 372 * s);
    m.lx = m.x + m.size + 22 * s; m.lw = std::min(400 * s, sc.x - m.lx - 12 * s); m.ly = m.y; m.row = 34 * s;
    const vec3 p = current ? current->position() : player.position();
    if (nav.sort == OWNED) m.row = std::min(m.row,m.size/29.f);
    if (nav.sort) for (size_t i = 0; i < world.data.landmarks.size(); i++) { const Landmark& l = world.data.landmarks[i]; if (onMap(l)) m.near_.push_back({glm::length(vec2(l.pos.x - p.x, l.pos.z - p.z)), (int)i}); }
    if (nav.sort == JOBS && !mission.active) for (size_t i = 0; i < contacts.size(); i++) m.near_.push_back({glm::length(vec2(contacts[i].pos.x - p.x, contacts[i].pos.z - p.z)), -1 - (int)i});
    std::sort(m.near_.begin(), m.near_.end());
    m.listY = m.ly + 44 * s + 2 * 36 * s + 12 * s + TABS[tabOf(nav.sort)].sorts.size() * m.row + 16 * s; m.rows = std::min((int)m.near_.size(), (int)((m.y + m.size - m.listY - 40 * s) / m.row));
    return m;
}

void Game::drawMapList(const MapPage& m) const {
    const float s = ui::scale(); const vec4 white(1, 1, 1, 0.95f), soft(0.72f, 0.75f, 0.82f, 0.95f), pink(1, 0.4f, 0.7f, 1);
    ui::rect(m.lx - 10 * s, m.ly, m.lw + 10 * s, m.size, vec4(0.02f, 0.02f, 0.05f, 0.72f));
    ui::text(m.lx + 4 * s, m.ly + 12 * s, "PORT SOLACE", 20 * s, pink);
    const float yt = m.ly + 44 * s, tw = (m.lw - 6 * s) / 3, y0 = yt + 2 * 36 * s + 12 * s; const int tab = tabOf(nav.sort);
    for (int t = 0; t < (int)std::size(TABS); t++) { const float x = m.lx - 4 * s + (t % 3) * tw, y = yt + (t / 3) * 36 * s; ui::rect(x, y, tw - 4 * s, 32 * s, t == tab ? vec4(1, 0.4f, 0.7f, 0.42f) : vec4(1, 1, 1, 0.08f)); const float f = 15 * s * std::min(1.f, (tw - 14 * s) / ui::textWidth(TABS[t].name, 15 * s)); ui::text(x + tw * 0.5f - 2 * s, y + 16 * s - f * 0.5f, TABS[t].name, f, t == tab ? white : soft, 1); }
    for (int k = 0; k < (int)TABS[tab].sorts.size(); k++) {
        const int i = TABS[tab].sorts[k]; int n = 0; for (auto& l : world.data.landmarks) n += matchesSort(i, l); if (i == OWNED) n = int(myCars.size()); if (i == JOBS) n = mission.active ? 1 : int(contacts.size());
        const float y = y0 + k * m.row; const bool on = i == nav.sort;
        if (on) ui::rect(m.lx - 4 * s, y, m.lw - 2 * s, m.row - 3 * s, vec4(1, 1, 1, 0.16f));
        ui::text(m.lx + 6 * s, y + 7 * s, SORTS[i].name, 17 * s, on ? white : soft); ui::text(m.lx + m.lw - 14 * s, y + 7 * s, std::to_string(n).c_str(), 17 * s, soft, 2);
    }
    if (!nav.sort || nav.sort == OWNED) {
        for (size_t i=0; i<myCars.size(); ++i) {
            const auto& car = myCars[i];
            vec3 pos = car.pos;
            bool lost = car.wrecked;
            for (const auto& e : vehicles) if (e.v->kept == car.id) {
                pos = e.v->position(); lost = e.v->wrecked; break;
            }
            bool driving = current && current->kept == car.id;
            bool selected = nav.sort == OWNED && valetCursor/2 == int(i);
            const vec4 mint(.34f,1.f,.72f,1.f);
            if (!lost && !driving) {
                vec2 q = vec2(m.x,m.y) + (vec2(pos.x,pos.z)+WORLD_HALF)/(2*WORLD_HALF)*m.size;
                if (selected) ui::circle(q.x,q.y,15*s,pink); mapicon::car(q.x,q.y,11*s);
            }
            if (nav.sort != OWNED) continue;
            const float y = m.listY+i*m.row, split = m.lw*.64f;
            if (selected) ui::rect(m.lx+(valetCursor%2?split:0.f),y-4*s,valetCursor%2?m.lw-split:split,m.row-2*s,vec4(1,.4f,.7f,.32f));
            const auto* model = vehicleLib.get(car.model);
            std::string name = std::to_string(i+1)+". "+(model?model->name:car.model);
            if (!lost && !driving) name += "  "+howFar(glm::length(pos-playerTargetPos()));
            float font = 15*s*std::min(1.f,(split-14*s)/std::max(1.f,ui::textWidth(name.c_str(),15*s)));
            ui::text(m.lx+5*s,y+3*s,name.c_str(),font,white);
            std::string action = lost?"Rebuild at garage":driving?"Driving":std::string(pendingValet==car.id && gameTime<confirmUntil?"Confirm $":"Deliver $")+std::to_string(valetPrice(car.model));
            ui::text(m.lx+split+5*s,y+3*s,action.c_str(),14*s,mint);
        }
        if (nav.sort == OWNED) {
            if (toastTimer > 0 && !toast.empty())
                ui::text(m.x+16*s,m.y+55*s,toast.c_str(),18*s,white);
            ui::text(m.lx+4*s,m.listY+myCars.size()*m.row+4*s,myCars.empty()?"Buy or register a car first":"Name: GPS   Price: valet   Left/right: select",14*s,soft);
            return;
        }
    }
    if (!nav.sort) { ui::text(m.lx + 6 * s, m.listY, "Pick a kind to see the nearest", 14 * s, soft); return; }
    for (int i = 0; i < m.rows; i++) {
        if (m.near_[i].second < 0) { // somebody with work
            const Contact& c = contacts[-1 - m.near_[i].second]; const float y = m.listY + i * m.row; const std::string far_ = howFar(m.near_[i].first); if (nav.picked && glm::length(nav.dest - vec2(c.pos.x, c.pos.z)) < 1.f) ui::rect(m.lx - 4 * s, y - 4 * s, m.lw - 2 * s, m.row - 3 * s, vec4(ROUTE, 0.28f));
            mapicon::pin(m.lx + 12 * s, y + 17 * s, 6 * s, !c.regional, c.bigReady()); ui::text(m.lx + 28 * s, y + 2 * s, c.name.c_str(), 15 * s, white); ui::text(m.lx + m.lw - 14 * s, y + 2 * s, far_.c_str(), 14 * s, soft, 2); continue; }
        const Landmark& l = world.data.landmarks[m.near_[i].second]; const float y = m.listY + i * m.row;
        const bool there = nav.picked && glm::length(nav.dest - vec2(l.pos.x, l.pos.z)) < 1.f;
        if (there) ui::rect(m.lx - 4 * s, y - 4 * s, m.lw - 2 * s, m.row - 3 * s, vec4(ROUTE, 0.28f));
        mapicon::draw(l, m.lx + 12 * s, y + 9 * s, 10 * s);
        const std::string far_ = howFar(m.near_[i].first); const float room = m.lw - 54 * s - ui::textWidth(far_.c_str(), 14 * s);
        std::string name = l.name; if (ui::textWidth(name.c_str(), 15 * s) > room * 1.15f) name = name.substr(0, name.find(',')); // the map shows where
        if (nav.sort != OWNED-1 && l.type == LT::Garage && current && (l.garage == 1 || l.garage == 3)) {
            bool eligible = false;
            for (auto& e : vehicles) if (e.v.get() == current)
                eligible = !e.mission && !e.police && !current->wrecked && current->stock().colors.size() != 1 && !(mission.active && mission.car == current);
            const auto& model = current->stock().id;
            auto card = traffic.security.card(current->bodyId().GetIndexAndSequenceNumber(), carPrice(model), current->condition(), current->kept, eligible, model);
            if (card.interested(l.garage)) name += " - Buys this car";
        }
        if (const char* label = robberyLabel(m.near_[i].second)) {
            name = name.substr(0,name.find(','));
            name += " / ";
            name += storeScanner ? label : "Robbable";
        }
        if (l.type == electronicsCounter() && SORTS[nav.sort].types.size() == 1) name += " - Electronics";
        const float size = 15 * s * std::min(1.f, room / std::max(ui::textWidth(name.c_str(), 15 * s), 1.f));
        ui::text(m.lx + 28 * s, y + 2 * s + (15 * s - size) * 0.5f, name.c_str(), size, white);
        ui::text(m.lx + m.lw - 14 * s, y + 2 * s, far_.c_str(), 14 * s, soft, 2);
    }
}

// The big map: a pointer moved by the right stick, or a click or a tap, picks where to go. Up and down go through the kinds of place.
void Game::updateMapPointer(float dt) {
    Actions& a = input->a;
    if (a.menuUp || a.menuDown) { nav.sort = nextSort(nav.sort, a.menuUp ? -1 : 1); nav.pointing = false; }
    if (nav.sort != OWNED || a.menuUp || a.menuDown) { valetCursor = 0; pendingValet=0; }
    const MapPage m = mapPage(); const float size = m.size; const vec2 o(m.x, m.y);
    vec2 look = a.lookStick;
    if (glm::length(look) > 0.12f) { nav.pointer = glm::clamp(nav.pointer + vec2(look.x, look.y) * (glm::length(look) * dt * 0.55f), vec2(0), vec2(1)); nav.pointing = true; }
    auto valet = [&](int cell) {
        if (cell < 0 || cell/2 >= int(myCars.size())) return;
        valetCursor = cell;
        MyCar& car = myCars[cell/2];
        Vehicle* live = liveCar(car.id);
        if (live && live == current) { showToast("Already driving this car"); return; }
        if (live ? live->wrecked : car.wrecked) { showToast("Rebuild this car at a garage"); return; }
        vec3 at = live ? live->position() : car.pos;
        if (cell%2) {
            int price = valetPrice(car.model);
            if (money < price) { showToast("Not enough cash"); return; }
            if (current || afloat() || wastedTimer >= 0 || bustedTimer >= 0 || transfer.remaining > 0) {
                showToast("Request delivery on foot"); return;
            }
            if (wantedStars || racing()) { showToast("Valet unavailable during pursuits or races"); return; }
            const auto* def = vehicleLib.get(car.model);
            if (!def || def->id != car.model) { showToast("Car unavailable"); return; }
            if (live && (live->occupied || live->burnTimer >= 0 || live->speed()>1.f ||
                         (mission.active && mission.car == live))) { showToast("Car in use or unsafe"); return; }
            const vec3 here = player.position();
            if (glm::length(at-here)<10.f) { showToast("Already nearby - no charge"); return; }
            if (pendingValet != car.id || gameTime >= confirmUntil) {
                pendingValet=car.id; confirmUntil=gameTime+5.;
                showToast("Confirm delivery for $"+std::to_string(price), 2.f);
                return;
            }
            pendingValet=0;
            float nearest = 140.f, yaw = 0;
            bool found = false;
            for (const auto& spot : world.data.parking) {
                float d = glm::length(spot.pos-here);
                if (d >= nearest || d < 5.f || std::fabs(spot.pos.y-here.y)>5.f) continue;
                bool clear = true;
                for (const auto& e : vehicles) if (glm::length(e.v->position()-spot.pos) <
                    (def->size.z+e.v->def.size.z)*.5f+.65f) { clear=false; break; }
                if (!clear) continue;
                for (const auto& ped : peds.peds) if (glm::length(ped.pos-spot.pos)<def->size.z*.5f+.6f) { clear=false; break; }
                if (!clear) continue;
                nearest=d; at=spot.pos; yaw=spot.yaw; found=true;
            }
            if (!found) { showToast("No clear parking nearby - try another block"); return; }
            if (live) { live->place(at,yaw); noteCar(*live); }
            else if (!bringCar(car,at,yaw)) { showToast("Delivery unavailable"); return; }
            money -= price;
            saveProgress();
            showToast("Valet: "+howFar(nearest)+" away - $"+std::to_string(price),3.f);
        } else showToast("Car marked on GPS",2.f);
        pendingValet=0; valetCursor=0;
        traffic.autoDrive.reason.clear();
        nav.dest = vec2(at.x,at.z); nav.picked=true; nav.timer=0;
        nav.path.clear(); nav.plannedTo=vec2(1e9f); nav.fresh();
        showMap=false;
    };
    if (nav.sort == OWNED && !myCars.empty()) {
        int count = int(myCars.size())*2;
        if (a.menuLeft || a.menuRight) {
            valetCursor = (valetCursor+count+(a.menuLeft?-1:1))%count;
            nav.pointing=false;
        }
        if (!nav.pointing && a.confirm && !a.pointerPressed) { valet(valetCursor%count); a.confirm=false; }
    }
    bool pick = nav.pointing && input->lastDevice == InputDevice::Gamepad && a.confirm;
    auto go = [&](int i) { const int k = m.near_[i].second; const vec3 p = k < 0 ? contacts[-1 - k].pos : world.data.landmarks[k].pos; setDestination(vec2(p.x, p.z)); };
    if (!nav.pointing && nav.sort && !m.near_.empty() && a.confirm) go(0); // the nearest of them
    if (a.pointerPressed && size > 1) {
        vec2 q = a.pointerPos, p = (q - o) / size;
        if (p.x >= 0 && p.y >= 0 && p.x <= 1 && p.y <= 1) { nav.pointer = p; pick = true; }
        else if (q.x > m.lx - 10 * ui::scale() && q.x < m.lx + m.lw && q.y >= m.ly && q.y <= m.ly + size) {
            const float us = ui::scale(), ty = q.y - m.ly - 44 * us; const int l = (int)std::floor((q.y - m.listY + 6 * us) / m.row), c = (int)std::floor((ty - 84 * us) / m.row), col = std::clamp((int)((q.x - m.lx + 4 * us) / ((m.lw - 6 * us) / 3)), 0, 2); const auto& now = TABS[tabOf(nav.sort)].sorts;
            if (ty >= 0 && ty < 72 * us) { nav.sort = TABS[(int)(ty / (36 * us)) * 3 + col].sorts[0]; nav.pointing=false; valetCursor=0; }
            else if (c >= 0 && c < (int)now.size()) { nav.sort = now[c]; nav.pointing=false; valetCursor=0; }
            else if (nav.sort == OWNED && l >= 0 && l < int(myCars.size()))
                valet(2*l + (q.x >= m.lx+m.lw*.64f ? 1 : 0));
            else if (l >= 0 && l < m.rows) go(l);
        }
        else if (input->lastDevice == InputDevice::Touch) showMap = false; // a tap beside the map closes it
    }
    if (pick) setDestination(nav.pointer * (2 * WORLD_HALF) - WORLD_HALF);
    a.lookStick = vec2(0); a.lookDelta = vec2(0); a.jumpPressed = a.firePressed = a.fire = false; a.menuUp = a.menuDown = false;
}
