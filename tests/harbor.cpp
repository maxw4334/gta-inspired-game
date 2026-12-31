// Ships and cranes (world/harbor.h): nothing jumps, a ship is never at the quay while it is somewhere else, and one standing on deck is
// carried along by it.
#include "game/physics.h"
#include "game/player.h"
#include "world/harbor.h"
#include "world/prefabs.h"
#include <cstdio>
static int bad = 0;
#define CHECK(x, ...) do { if (!(x)) { bad++; printf("FAILED %s: ", #x); printf(__VA_ARGS__); puts(""); } } while (0)
int main() {
    Placed b; b.id = "b"; b.model = "port.berth"; b.pos = vec3(-690, 0, -1969); Placed c; c.id = "c"; c.model = "port.crane"; c.pos = vec3(-706, 2.52f, -1952.3f); const std::vector<Placed> all{b, c};
    harbor::Ship was = harbor::ship(b, 0); harbor::Crane cw = harbor::crane(all, c, 0); int came = 0, left = 0, landed = 0; float fastest = 0, jerk = 0;
    for (int i = 1; i < 60 * 1100; i++) { const double t = i / 60.0; const auto s = harbor::ship(b, t); const auto k = harbor::crane(all, c, t);
        if (s.which == was.which) { const float v = glm::length(s.pos - was.pos) * 60; fastest = std::max(fastest, v); CHECK(v < 25, "%.1f m/s at %.1f", v, t); } else CHECK(std::fabs(s.pos.x - b.pos.x) > 900, "changed ships at %.0f m", s.pos.x - b.pos.x);
        if (s.moored && !was.moored) { came++; CHECK(glm::length(vec2(s.pos.x - b.pos.x, s.pos.z - b.pos.z)) < 0.1f, "tied up away from its place"); } if (!s.moored && was.moored) left++;
        jerk = std::max({jerk, std::fabs(k.out - cw.out) * 60, std::fabs(k.low - cw.low) * 60}); if (k.onQuay && !cw.onQuay) { landed++; CHECK(std::fabs(25.4f - k.low - 2.78f - 0.02f) < 0.06f, "set down %.2f above the wharf", 25.4f - k.low - 2.78f); }
        CHECK(!(k.loaded && k.onQuay), "in two places at %.1f", t); if (k.loaded != cw.loaded) CHECK(std::fabs(k.low - cw.low) < 0.02f, "let go of it on the move at %.1f", t); was = s; cw = k; if (bad > 8) break; }
    printf("ships came %d, left %d; %d containers landed; ship at most %.1f m/s, crane %.1f m/s\n", came, left, landed, fastest, jerk); CHECK(came >= 2 && left >= 2 && landed >= 2, "nothing went on"); CHECK(jerk < 6, "crane jerks");
    Placed r; r.pos = vec3(1031, 0, -1500); r.rot = glm::angleAxis(PI / 2, vec3(0, 1, 0)); Slip sl; sl.at = vec3(-7, 0, -15.3f); sl.from = 1050; sl.until = 1430; sl.every = 80; harbor::Boat bw; int calls = 0; float quick = 0, turn = 0;
    for (int i = 0; i < 1440 * 120; i++) { const float min = i / 120.f; const auto q = harbor::boat(r, sl, min); if (q.here && bw.here) { quick = std::max(quick, glm::length(q.pos - bw.pos) * 60); turn = std::max(turn, std::fabs(wrapAngle(q.yaw - bw.yaw)) * 60); } if (q.here != bw.here) { CHECK(!q.tied && !bw.tied, "came out of nothing at the dock"); if (q.here) calls++; } CHECK(!q.here || min >= 1050 || min < 12, "called at %.0f", min); CHECK(q.pos.x < 1031 || !q.here, "boat on the land side"); bw = q; if (bad > 8) break; }
    printf("boats called %d times, at most %.1f m/s, turning %.2f rad/s\n", calls, quick, turn); CHECK(calls >= 3 && quick < 14 && turn < 1.5f, "boats");
    const auto* m = prefabs::model("port.berth"); CHECK(m, "no berth"); if (!m) return 1; const auto* a = prefabs::model("port.apron.cars"); CHECK(a && a->parks.size() > 12, "no cars on the wharf");
    // on deck, from before it casts off until it is well out
    Physics ph; ph.init(); double t = 0; while (!harbor::ship(b, t).moored || harbor::ship(b, t + 1).moored) t += 0.25; harbor::Ship s = harbor::ship(b, t); auto body = ph.addMovingBoxes(m->boxes, s.pos, b.rot); Player p; const vec3 at = s.pos + vec3(-23, 6.5f, 6.0f); p.init(ph, at, 0); vec3 rel(0);
    for (int i = 0; i < 60 * 60; i++) { t += 1 / 60.0; s = harbor::ship(b, t); ph.moveBody(body, s.pos, b.rot, 1 / 60.f); ph.step(1 / 60.f); p.fixedUpdate(1 / 60.f, vec2(0), false, false); if (i == 90) rel = p.position() - s.pos; if (i > 90 && i % 600 == 0) CHECK(glm::length(p.position() - s.pos - rel) < 0.8f, "slid %.2f m on deck after %d s", glm::length(p.position() - s.pos - rel), i / 60); }
    printf("carried %.0f m along the coast, %.2f m from where he stood\n", s.pos.x - b.pos.x, glm::length(p.position() - s.pos - rel)); CHECK(s.pos.x - b.pos.x > 100, "the ship did not sail");
    puts(bad ? "FAILED" : "harbor: ok"); return bad != 0;
}
