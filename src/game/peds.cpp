#include "game/curb.h"
#include "builder/district.h"
#include <map>
#include "game/street_awareness.h"
#include "game/peds.h"
#include "game/city.h"
#include "game/district_life.h"
#include "game/pace.h"
#include "game/ped_recovery.h"
#include "game/vehicle.h"
#include "game/footnav.h"
#include <algorithm>

static void blendRecovery(const Ped& p, BonePose& bp) { if (p.rise) riseBlend(*p.rise, p.fall, bp); }

// Motion capture for those near enough to tell. Each walks in their own way: some with a phone, some hands in pockets, some in a hurry.
static void capture(Ped& p, float away, float dt) {
    HumanPose& o = p.pose; const bool armed = p.cop || p.gang || p.hostile;
    const float k = p.balance.on || p.dive > 0 || o.ground > 0 || o.airborne > 0.5f || away > (o.mo.k > 0 ? 48.f : 42.f) ? 0.f : 1.f;
    const float own = o.seed * 0.61803f - std::floor(o.seed * 0.61803f);
    const mocap::Style how = o.limp > 0.3f ? (o.woundSide > 0 ? mocap::LimpL : mocap::LimpR) : armed ? mocap::Street : p.social.phone && ped_social::calm(p) ? mocap::Phone
                           : o.trait == 1 ? mocap::Phone : o.trait == 3 ? mocap::Pockets : o.trait == 2 ? mocap::Rushed : own > 0.86f ? mocap::Strut : mocap::Street;
    const float turn = clampf(o.bank / std::max(0.012f * std::max(o.speed, 0.4f), 1e-3f), -3.f, 3.f); // advance() has just smoothed it
    p.mover.step(o, o.move + o.accel * 0.2f, turn, how, k, dt, away < 15.f ? 8.f : 4.f);
}

// How fast the hurt can still go: a share of what they meant to, and never more than the wound lets anybody do (m/s).
static float share(const Ped& p) { return (1.f - 0.62f * p.pose.limp) * (p.breath > 0 ? 0.45f : 1.f) * (1.f - 0.25f * p.hurt) * (1.f - 0.4f * p.unsteady); }
static float most(const Ped& p) {
    const float bad = std::max(p.lame[0], p.lame[1]), other = std::min(p.lame[0], p.lame[1]); float v = 99.f;
    if (bad > 0.15f) v = other > 0.3f ? 0.45f : lerpf(1.35f, 0.80f, bad);     // a leg: a hobble, whoever is behind them
    if (p.torn > 0.15f) v = std::min(v, lerpf(2.3f, 1.35f, p.torn));          // every step jolts it: a stiff, hunched hurry at best
    if (p.pain > 0.2f && (p.pose.woundAt == 0 || p.pose.woundAt == 1)) v = std::min(v, lerpf(2.2f, 1.1f, saturate((p.pain - 0.2f) / 0.5f)));
    return p.swat ? v * 1.5f : v;
}
static float hurtPace(const Ped& p, float wanted) { return p.halt > 0 ? 0.f : std::min(wanted * share(p), most(p)); }
InjuryState injuryState(const Ped& p) {
    InjuryState s; const float bad = std::max(p.lame[0], p.lame[1]);
    s.injuredLeg = bad > 0.15f; s.bothLegs = std::min(p.lame[0], p.lame[1]) > 0.3f; s.injuredGunArm = p.numb[1] > 0;
    s.maxSpeed = most(p); s.canSprint = s.maxSpeed > 5.f; s.downed = p.state == Ped::Down;
    s.aimSway = std::min(1.f, 0.6f * p.torn + 0.5f * p.pain + (p.breath > 0 ? 0.3f : 0.f));
    return s;
}
// Wounds: a moment, then a hand goes to it and stays there a good while; a shot leg limps for longer.
static void ouch(Ped& p, float dt) {
    p.hurtIn -= dt;
    if (p.hurtIn <= 0) p.pose.wound += clampf(p.hurt - p.pose.wound, -dt, dt * 5.f);
    const bool shot = p.pain > 0.05f && !p.swat, legs = std::max(p.lame[0], p.lame[1]) > 0.15f; // bent over it on the move, and further when they have to stop
    const float stoop = !shot ? 0.f : p.halt > 0 ? 1.f : 0.8f * saturate(p.pain * 2.4f) * (1.f - 0.7f * p.pose.aim);
    p.pose.stoop += clampf(stoop - p.pose.stoop, -dt * 1.5f, dt * 3.f);
    if (p.upright) return;
    p.hurt = std::max(p.pain, p.hurt - dt * 0.11f);
    if (p.hurt <= 0) p.pose.wound = std::max(0.f, p.pose.wound - dt);
    const float gone = std::max(p.lame[0], p.lame[1]);
    if (gone > 0 && p.pose.woundAt != 3) p.pose.woundSide = p.lame[0] > p.lame[1] ? 1.f : -1.f; // the limp follows the worse leg
    float limp = std::max(p.pose.woundAt == 3 && p.hurt > p.pain + 0.01f ? 1.f : 0.f, gone);
    p.pose.limp += clampf(limp - p.pose.limp, -dt * 0.10f, dt * 3.f);
    p.yaw += p.spin * dt; p.spin *= std::exp(-4.f * dt);
    for (int i = 0; i < 2; i++) p.pose.slack[i] += clampf((p.numb[i] > 0 ? 1.f : 0.f) - p.pose.slack[i], -dt * 1.6f, dt * 7.f);
    p.pose.fold += clampf((p.pose.woundAt == 0 && p.pain > 0 ? smoothstepf(0.35f, 0.9f, p.hurt) : 0.f) - p.pose.fold, -dt * 0.8f, dt * 4.5f);
}

static float densityFor(District d) {
    switch (d) {
    case District::Downtown: return 1.0f;
    case District::Beach: return 1.0f;
    case District::Midtown: case District::Meridian: return 0.8f;
    case District::Brava: return 0.6f;
    case District::Residential: case District::Islet: return 0.35f;
    case District::Industrial: case District::Port: return 0.25f;
    default: return 0.2f;
    }
}

void PedSystem::init(const WorldData* w, Physics* p, Ragdolls* r, bool lowEnd) {
    world = w; phys = p; rags = r;
    maxPeds = lowEnd ? 24 : 48;
}

vec2 PedSystem::cornerPos(const SidewalkLoop& l, int k, float off) const {
    vec2 mn = l.mn + vec2(off), mx = l.mx - vec2(off);
    switch (k & 3) {
    case 0: return mn;
    case 1: return {mx.x, mn.y};
    case 2: return mx;
    default: return {mn.x, mx.y};
    }
}

int PedSystem::loopAt(vec2 p, float pad) const {
    for (size_t i = 0; i < world->sidewalks.size(); i++) {
        auto& l = world->sidewalks[i];
        if (p.x > l.mn.x - pad && p.x < l.mx.x + pad && p.y > l.mn.y - pad && p.y < l.mx.y + pad) return (int)i;
    }
    return -1;
}

float PedSystem::groundAt(const Ped& p) const {
    RayHit h = phys->castRay(p.pos + vec3(0, 1.2f, 0), vec3(0, -1, 0), 4.f, true);
    if (h.hit && h.fraction < 0.004f) return std::min(p.pos.y, world->heightAt(p.pos.x, p.pos.z) + 0.15f); // their chest is inside something: that is no ground, or they climb it
    float t = world->heightAt(p.pos.x, p.pos.z);
    return h.hit ? std::max(h.point.y, t) : t;
}

void PedSystem::nextTarget(Ped& p) {
    const SidewalkLoop& l = world->sidewalks[p.loop];
    if (p.state == Ped::Cross) {
        p.state = Ped::Walk;
        p.corner = (p.corner + p.dir) & 3;
        p.target = cornerPos(l, p.corner, p.laneOff);
        return;
    }
    // at a corner: sometimes cross the street to the next block straight ahead
    vec2 here = cornerPos(l, p.corner);
    vec2 v = here - cornerPos(l, p.corner - p.dir);
    if (!l.sand && glm::length(v) > 0.1f && rng.chance(0.35f)) {
        v = glm::normalize(v);
        for (float t = 6.f; t < 40.f; t += 2.f) {
            vec2 q = here + v * t;
            int nl = loopAt(q, 0.6f);
            if (nl >= 0 && nl != p.loop) {
                const SidewalkLoop& L = world->sidewalks[nl]; if (L.sand) break;
                int best = 0; float bd = 1e9f;
                for (int k = 0; k < 4; k++) { float d = glm::length(cornerPos(L, k) - q); if (d < bd) { bd = d; best = k; } }
                if (bd > 8.f) break;
                // keep walking the same way: pick the direction whose next corner continues along v
                int nd = glm::dot(cornerPos(L, best + 1) - cornerPos(L, best), v) > 0 ? 1 : -1;
                p.originLoop=p.loop; p.originCorner=p.corner; p.originDir=p.dir;
                p.scan=.65f;p.crossStart={p.pos.x,p.pos.z}; p.rushing=p.crossing=false;
                p.loop = nl; p.corner = best; p.dir = nd;
                p.target = cornerPos(L, best, p.laneOff);
                p.state = Ped::Cross; p.waitNode = -1;
                float closest = 1e9f;
                for (size_t n = 0; n < world->nodes.size(); n++) {
                    const RoadNode& N = world->nodes[n];
                    float nd = glm::length(N.pos - (here + v * (t * 0.5f)));
                    if (N.control == RoadNode::Lights && nd < N.size + 6.f && nd < closest) { closest = nd; p.waitNode = (int)n; p.waitDir = v; }
                }
                return;
            }
        }
    }
    p.corner = (p.corner + p.dir) & 3;
    p.target = cornerPos(l, p.corner, p.laneOff);
}

void PedSystem::startFlee(Ped& p, vec3 from) {
    if (!p.alive() || p.state == Ped::Down || p.cop || p.gang || p.staff || (p.hostile && p.weapon)) { p.threat = from; return; }
    if (p.state != Ped::Flee) p.fledFor = 0;
    p.state = Ped::Flee;
    p.hostile = false; p.calling = -1; p.held = 0; p.crouch = 0; p.aiming = false;
    if (p.pose.trait == 1 || p.pose.trait == 3) p.pose.trait = 0; // phone and pockets forgotten
    p.threat = from;
    p.panic = rng.range(9.f, 15.f);
    vec3 away = p.pos - from; away.y = 0;
    if (glm::length(away) < 0.1f) away = vec3(rng.range(-1, 1), 0, rng.range(-1, 1));
    away = glm::normalize(away);
    p.vel = away * rng.range(pace::FLEE_LOW, pace::FLEE_HIGH);
}

void PedSystem::cower(Ped& p, vec3 from, float time) {
    if (!p.alive() || p.state == Ped::Down || p.cop || p.gang) return;
    p.state = Ped::Cower; p.hostile = false; p.aiming = false; p.calling = -1; p.held = 0;
    p.threat = from; p.panic = time; p.vel = vec3(0);
    p.pose.trait = 0;
}

void PedSystem::spawnAround(vec3 pp, vec3 camPos, vec3 camFwd) {
    const vec2 here(pp.x, pp.z);
    // Sand loops are much longer than most sidewalk loops. Weight the
    // candidates rather than multiplying an already saturated probability.
    struct Candidate { int loop; float cumulative; };
    std::vector<Candidate> cand;
    float total=0;
    for (size_t i = 0; i < world->sidewalks.size(); i++) {
        const auto& loop = world->sidewalks[i];
        const vec2 nearest = glm::clamp(here, loop.mn, loop.mx);
        if (glm::length(nearest - here) >= 116.f) continue;
        float weight=loop.sand ? builder::sandWeight(builder::districtRules(int(loop.district)),localHour) : 1.f;
        if(weight<=0)continue;
        // A density below one also throttles an isolated stretch of sand
        // where candidate weights alone would divide out.
        if(weight<1.f && !rng.chance(weight))continue;
        total+=std::max(1.f,weight);
        cand.push_back({int(i),total});
    }
    if (cand.empty()) return;
    const bool regular = spawnMin > 20.f;
    const float minimum = regular ? 22.f : spawnMin;
    for (int tries = 0; tries < 10 && (int)peds.size() < maxPeds; tries++) {
        const float draw=rng.f()*total;
        auto pick=std::find_if(cand.begin(),cand.end(),[&](auto& c){return draw<c.cumulative;});
        int li=(pick==cand.end()?cand.back():*pick).loop;
        auto& l = world->sidewalks[li];
        const vec2 mid = (l.mn+l.mx)*.5f;
        const auto area = district_life::area(l.district,mid.x,mid.y);
        const auto life = district_life::at(area,localHour);
        if (!rng.chance(area == district_life::Area::Other ? densityFor(l.district) : life.foot)) continue;
        Ped p;
        p.loop = li;
        p.dir = rng.chance(0.5f) ? 1 : -1;
        int k = rng.irange(0, 3);
        p.laneOff = rng.range(-0.9f, 0.9f);
        vec2 a = cornerPos(l, k, p.laneOff), b = cornerPos(l, k + p.dir, p.laneOff);
        // Favor nearby sidewalk segments, including long blocks whose centres
        // are outside the old radius. Leave some slots for the street ahead.
        vec2 q(0);
        float best = 116.f;
        const bool local = regular && tries % 3 != 0;
        for (int sample = 0; sample < (local ? 4 : 1); ++sample) {
            const int edge = (k + sample) & 3;
            const vec2 start = cornerPos(l, edge, p.laneOff);
            const vec2 end = cornerPos(l, edge + p.dir, p.laneOff);
            const vec2 point = glm::mix(start, end, rng.f());
            const float range = glm::length(point - here);
            if (range < minimum || range >= best) continue;
            const vec3 view = vec3(point.x, l.y, point.y) - camPos;
            if (regular && street_awareness::visible(glm::length(view), glm::dot(view, camFwd))) continue;
            best = range; q = point; a = start; b = end;
            p.corner = (edge + p.dir) & 3;
        }
        if (best >= 116.f) continue;
        const float ground=l.sand ? world->heightAt(q.x,q.y) : l.y;
        if(l.sand && ground<=WATER_LEVEL+.1f)continue;
        p.pos = vec3(q.x, ground, q.y);
        bool crowded = false;
        for (const auto& other : peds)
            if (glm::length(other.pos - p.pos) < 2.f) { crowded = true; break; }
        if (crowded) continue;
        p.target = b;
        p.speed = rng.range(0.95f, 1.42f);
        p.scale = rng.range(0.90f, 1.10f);
        p.outfit = cast(rng);
        p.pose.phase = rng.range(0, 6.28f);
        p.pose.time = rng.range(0, 10); p.pose.seed = rng.range(0, 10);
        if (rng.chance(life.phone)) p.social.phoneUser = true; else if (rng.chance(0.2f)) p.pose.trait = 2; else if (rng.chance(0.12f)) p.pose.trait = 3; else if (rng.chance(0.22f)) p.pose.trait = 4;
        if (p.outfit.female) p.scale *= 0.94f;
        p.hasCash = rng.chance(0.8f);
        {
            bool rough = l.district == District::Industrial || l.district == District::Port || area == district_life::Area::Marsh;
            float t = rng.f();
            static const int force = getenv("BK_TEMPER") ? atoi(getenv("BK_TEMPER")) : -1; // debug: everyone alike
            p.temper = force >= 0 ? (Ped::Temper)force : t < (rough ? 0.16f : 0.07f) ? Ped::Armed : t < (rough ? 0.45f : 0.25f) ? Ped::Brave : t < 0.55f ? Ped::Timid : Ped::Runner;
            p.react = rng.range(0.45f, 1.3f);
        }
        vec2 d = b - a;
        p.yaw = std::atan2(d.x, d.y);
        p.id = nextId++;
        // now and then it's an officer walking the beat
        int beat = 0;
        for (auto& o : peds) if (o.cop && o.unit < 0 && o.alive()) beat++;
        static const bool none = getenv("BK_NOBEAT") != nullptr; if (none || beatHeld) beat = 1000; // debug: nobody on patrol
        if (beat < (l.district == District::Downtown ? 3 : 2) && rng.chance(life.beat)) { dressCop(p); p.speed = 1.12f; }
        Rng social(p.id + 0x5ba134u);
        if (!p.cop && area != district_life::Area::Other) {
            if (area == district_life::Area::Marsh) p.speed *= .84f;
            if (!p.social.phoneUser && social.chance(life.jog)) {
                p.speed = social.range(2.15f,2.9f);
                p.pose.trait = 2;
            } else if (area == district_life::Area::Core && p.social.phoneUser) {
                p.pose.trait = 1;
            }
        }
        p.social.phase = social.range(0.f, 23.f);
        if (!p.cop && p.speed < 2.f && (int)peds.size() + 2 <= maxPeds && social.chance(life.pairs) &&
            glm::length(q - a) > 6.f && glm::length(b - q) > 6.f) {
            Ped other = p;
            other.laneOff = ped_social::secondLane(p.laneOff);
            other.target = cornerPos(l, p.corner, other.laneOff);
            vec2 forward = glm::normalize(d), shift = other.target - b;
            vec2 side = q + shift - forward * glm::dot(shift, forward);
            other.pos = vec3(side.x, l.y, side.y);
            vec3 view = other.pos - camPos;
            float range = glm::length(view);
            if (!regular || !street_awareness::visible(range, glm::dot(view, camFwd))) {
                other.id = nextId++;
                p.companion = other.id;
                other.companion = p.id;
                other.outfit = cast(social, &p.outfit);
                other.scale = social.range(0.90f, 1.10f) * (other.outfit.female ? 0.94f : 1.f);
                other.pose.trait = 0;
                other.pose.phase = social.range(0.f, 6.28f);
                other.pose.seed = social.range(0.f, 10.f);
                other.pose.time = social.range(0.f, 10.f);
                other.hasCash = social.chance(0.8f);
                other.react = social.range(0.45f, 1.3f);
                other.social.phoneUser = false;
                peds.push_back(other);
            }
        }
        peds.push_back(p);
    }
}

// Someone new: a few are drawn, and the one least like anybody already out there gets the part.
Outfit PedSystem::cast(Rng& r, const Outfit* also) const {
    Outfit best; float bs = 1e9f;
    for (int i = 0; i < 6; i++) {
        Outfit o = randomPerson(r);
        float s = also ? alike(o, *also) : 0.f;
        for (auto& p : peds) if (!p.cop) s = std::max(s, alike(o, p.outfit));
        if (s < bs) { bs = s; best = o; }
        if (s < 0.45f) break;
    }
    return best;
}

void PedSystem::dressCop(Ped& p) {
    p.cop = true;
    p.weapon = 1;
    p.health = 120;
    p.hasCash = rng.chance(0.5f);
    p.scale = rng.range(0.97f, 1.06f);
    p.outfit = policeOutfit(rng, false);
    p.pose.trait = 0; p.pose.seed = rng.range(0, 10);
    p.fireTimer = rng.range(0.6f, 1.4f);
}

uint32_t PedSystem::spawnCop(vec3 pos, float yaw, int weapon, int unit, bool swat) {
    Ped p;
    dressCop(p);
    p.pos = pos; p.yaw = yaw;
    p.state = Ped::Police;
    p.id = nextId++;
    p.weapon = weapon; p.unit = unit;
    p.goal = pos;
    if (swat) {
        p.swat = p.helmet = true;
        p.health = 220;
        p.scale = rng.range(1.02f, 1.1f);
        p.outfit = policeOutfit(rng, true);
    }
    peds.push_back(p);
    return p.id;
}

void PedSystem::resumeWalk(Ped& p) {
    p.aiming = false; p.copMove = 0; p.tactic = 0; p.crouch = 0; p.pose.crouch = 0; p.pose.aim = 0; p.path.clear();
    int li = loopAt(vec2(p.pos.x, p.pos.z), 25.f);
    p.hostile = false;
    if (li < 0) { if (p.cop) p.state = Ped::Police; else startFlee(p, p.threat); return; } // nowhere to walk: stand by
    const SidewalkLoop& l = world->sidewalks[li];
    int best = 0; float bd = 1e9f;
    for (int k = 0; k < 4; k++) { float d = glm::length(cornerPos(l, k) - vec2(p.pos.x, p.pos.z)); if (d < bd) { bd = d; best = k; } }
    p.loop = li; p.corner = best; p.target = cornerPos(l, best, p.laneOff);
    p.dir = rng.chance(0.5f) ? 1 : -1;
    p.state = Ped::Walk;
}

uint32_t PedSystem::spawnGang(vec3 pos, float yaw, int weapon, uint32_t shirt, float health, Sex sex) {
    Ped p;
    p.pos = pos; p.yaw = yaw;
    p.gang = true; p.state = Ped::Police;
    p.id = nextId++;
    p.weapon = weapon;
    p.goal = pos;
    p.health = health;
    p.hasCash = true;
    p.scale = rng.range(0.95f, 1.07f);
    p.outfit = randomPerson(rng, sex);
    p.outfit.shirt2 = rgb(0x18181a);
    static const uint8_t TOPS[] = {TOP_TEE, TOP_TANK, TOP_HOODIE, TOP_TEE, TOP_JACKET};
    p.outfit.top = TOPS[rng.next() % 5];
    p.outfit.bottom = BOT_JEANS; p.outfit.shoe = rng.chance(0.6f) ? SHOE_SNEAKER : SHOE_BOOT;
    p.pose.seed = rng.range(0, 10);
    static const uint32_t PANTS[] = {0x1a1a1a, 0x2a3a5a, 0x4a4a4a, 0x3a2a1a};
    p.outfit.shirt = rgb(shirt);
    p.outfit.pants = rgb(PANTS[rng.next() % std::size(PANTS)]);
    p.outfit.shoes = rgb(rng.chance(0.5f) ? 0xf0f0f0 : 0x101010);
    p.outfit.hat = rng.chance(0.5f) ? (rng.chance(0.6f) ? HAT_CAP : HAT_BEANIE) : HAT_NONE; // in the crew colour
    p.outfit.hatColor = p.outfit.hat ? rgb(shirt) * 0.8f : rgb(0x121214);
    p.outfit.looks.pattern = 0; p.outfit.looks.trousers = 0; p.outfit.looks.backpack = false;
    if (p.outfit.hairStyle == HAIR_AFRO && p.outfit.hat) p.outfit.hairStyle = HAIR_BUZZ;
    p.fireTimer = rng.range(0.6f, 1.4f);
    peds.push_back(p);
    return p.id;
}

uint32_t PedSystem::spawnActor(vec3 pos, float yaw) {
    Ped p; p.pos = pos; p.yaw = yaw; p.goal = pos; p.actor = true; p.state = Ped::Police; p.weapon = 0; p.id = nextId++;
    p.outfit = cast(rng); p.scale = rng.range(0.95f, 1.05f); p.pose.seed = rng.range(0, 10); p.temper = Ped::Brave;
    peds.push_back(p);
    return p.id;
}

Ped* PedSystem::find(uint32_t id) {
    for (auto& p : peds) if (p.id == id) return &p;
    return nullptr;
}

void PedSystem::dropRag(Ped& p) {
    if (p.rag) rags->release(p.rag);
    p.rag = 0;
}

void PedSystem::remove(uint32_t id) {
    if (Ped* p = find(id)) dropRag(*p);
    peds.erase(std::remove_if(peds.begin(), peds.end(), [&](const Ped& p) { return p.id == id; }), peds.end());
}

void PedSystem::spawnFleeing(vec3 pos, vec3 from, const Outfit* who) {
    Ped p;
    p.pos = pos;
    p.outfit = cast(rng);
    p.scale = rng.range(0.95f, 1.05f);
    p.loop = loopAt(vec2(pos.x, pos.z), 30.f);
    p.id = nextId++;
    if (who) p.outfit = *who;
    startFlee(p, from);
    peds.push_back(p);
}

void PedSystem::alarm(vec3 at, float radius) {
    if (noises.size() < 32) noises.push_back({at, radius});
    for (auto& p : peds)
        if (float d = glm::length(p.pos - at); d < radius) {
            // A distant burst should not restart a call on every shot.
            if (p.calling >= 0 && d > 9.f) continue;
            // Probe a short, sidewalk-only path to a position occluded from the shot.
            if(p.state==Ped::Walk && !p.staff && !p.cop && !p.gang && d>5 &&
               p.loop>=0 && p.loop<int(world->sidewalks.size())){
                auto& loop=world->sidewalks[p.loop];
                vec2 feet(p.pos.x,p.pos.z);
                for(vec2 axis:{vec2(1,0),vec2(-1,0),vec2(0,1),vec2(0,-1)}){
                    vec2 q=feet+axis*2.6f;
                    if(glm::any(glm::lessThan(q,loop.mn)) || glm::any(glm::greaterThan(q,loop.mx)))continue;
                    vec3 eye=p.pos+vec3(0,.8f,0),move(axis.x,0,axis.y);
                    vec3 shot=at+vec3(0,1.f,0)-eye-move*2.6f;
                    if(!phys->castRay(eye,move,2.95f,true).hit &&
                       phys->castRay(eye+move*2.6f,glm::normalize(shot),glm::length(shot)-.4f,true).hit){
                        cower(p,at,5);p.shelter=q;p.coverTime=1.25f;break;
                    }
                }
                if(p.coverTime>0)continue;
            }
            // too scared to run: down behind their hands until it stops
            if (p.temper == Ped::Timid && (p.state == Ped::Walk || p.state == Ped::Cross) && d > 6.f && rng.chance(0.45f)) cower(p, at, rng.range(4.f, 8.f));
            else if (p.state == Ped::Cower && p.calling < 0 && rng.chance(0.7f)) p.panic = std::max(p.panic, rng.range(3.f, 6.f));
            else startFlee(p, at);
        }
}

void PedSystem::bones(const Ped& p, BonePose& bp, mat4& root) const {
    if (p.rag && rags->pose(p.rag, 1.f, bp)) { root = glm::scale(mat4(1.f), vec3(rags->scale(p.rag))); return; }
    HumanPose pose = p.pose; pose.girth = girthOf(p.outfit);
    root = glm::rotate(glm::translate(mat4(1.f), p.pos), p.yaw, vec3(0, 1, 0));
    if (p.dive > 0) root = glm::rotate(glm::translate(root, vec3(0, 0.16f * p.dive, 0)), p.dive * PI * 0.46f, vec3(1, 0, 0));
    root = glm::scale(root, vec3(p.scale)); if (p.hung) root = p.hang;
    if (p.limp) { bp = *p.limp; root = p.hang; return; }
    solveHuman(skeleton(p.outfit.female), pose, bp);
    blendRecovery(p, bp);
}

void PedSystem::shootAt(int idx, int part, int side, vec3 from, float amount, float push) {
    Ped& p = peds[idx]; BonePose bp; mat4 root; bones(p, bp, root);
    body_hit::Limb l[16]; const Skeleton& sk = skeleton(p.outfit.female); const int n = body_hit::limbs(sk, l);
    int k = -1; for (int i = 0; i < n; i++) if (l[i].part == part) { k = i; if (l[i].bone < B_CLAV_L || (l[i].bone >= B_CLAV_R && l[i].bone < B_THIGH_L) == (side == 1 && part != body_hit::Thigh && part != body_hit::Shin) || (l[i].bone >= B_THIGH_R && side == 1)) { if (l[i].bone < B_CLAV_L || ((l[i].bone >= B_CLAV_R && l[i].bone < B_THIGH_L) || l[i].bone >= B_THIGH_R) == (side == 1)) break; } }
    if (k < 0) return;
    const Xf& x = bp.b[l[k].bone]; const vec3 to = vec3(root * vec4(x.p + x.q * ((l[k].a + l[k].b) * 0.5f), 1)), dir = glm::normalize(to - from);
    body_hit::Hit h; const mat4 inv = glm::inverse(root);
    if (!body_hit::cast(sk, bp, vec3(inv * vec4(from, 1)), glm::normalize(vec3(inv * vec4(dir, 0))), 0.085f, h)) return;
    h.ped = idx; h.dist *= glm::length(vec3(root[0])); h.at = from + dir * h.dist;
    h.impact.attackerPos=from; h.impact.shotDir=dir; h.impact.worldPos=h.at;
    damage(idx, amount, dir * push, &h);
}

void PedSystem::died(Ped& p) {
    p.state = Ped::Dead; p.timer = 0;
    killedThisFrame++;
    if (p.hasCash) { pickups.push_back({p.pos + vec3(0, 0.3f, 0), rng.irange(5, 60)}); p.hasCash = false; }
}

// What a wound goes on doing after the shot.
void PedSystem::wounded(Ped& p, float dt) {
    for (float& n : p.numb) n = std::max(0.f, n - dt);
    p.breath = std::max(0.f, p.breath - dt);
    if (p.bleed <= 0 || p.state == Ped::Dead) return;
    p.health -= p.bleed * dt;
    p.bleed *= std::exp(-0.055f * dt); if (p.bleed < 0.15f) p.bleed = 0;
    if (p.health < 30.f) p.unsteady = std::max(p.unsteady, 0.75f - p.health * 0.02f); // legs going as the blood does
    if (p.health > 0) return;
    const bool up = p.state != Ped::Down;
    died(p);
    if (up) { p.state = Ped::Down; topple(p, vec3(std::sin(p.yaw), 0, std::cos(p.yaw)) * 0.5f + p.vel * 0.4f); p.state = Ped::Dead; }
}

void PedSystem::damage(int idx, float amount, vec3 impulse, const body_hit::Hit* shot) {
    if (idx < 0 || idx >= (int)peds.size()) return;
    Ped& p = peds[idx];
    using namespace body_hit;
    const vec3 flat(impulse.x, 0, impulse.z);
    const quat inv = glm::angleAxis(-p.yaw, vec3(0, 1, 0));
    const Part part = shot ? shot->part : Chest;
    const float beforeHit=p.health;
    const bool head = shot && part <= Neck;
    const float force = std::min(amount / 38.f, 1.6f); // against a pistol round
    const float vest = shot && p.swat && (part == Chest || part == Belly || part == Shoulder) ? 0.36f : 1.f; // plates in front, behind and over the shoulders; arms, legs and hips have nothing
    if (shot && part == Head && (p.helmet || p.dazed > 0) && p.state != Ped::Dead) { // the helmet takes it and goes flying. Whatever comes next finds a head
        if (p.helmet) {
            if (getenv("BK_PED_TRACE")) LOGI("helmet off, health %.0f", p.health);
            p.helmet = false; p.dazed = 0.12f; p.outfit.hat = HAT_NONE;
            helmets.push_back({shot->at, impulse * 0.9f + vec3(rng.range(-0.8f, 0.8f), rng.range(2.2f, 3.4f), rng.range(-0.8f, 0.8f))});
            p.unsteady = std::min(0.95f, p.unsteady + 0.35f); p.pose.jolts.knock(Jolts::Head, glm::cross(shot->lever, inv * impulse / std::max(glm::length(impulse), 0.01f)) * 90.f); stagger(p, flat * 1.2f);
            p.fireTimer = std::max(p.fireTimer, 0.9f); p.health -= 10.f; if (p.health <= 0) p.health = 1.f;
        }
        p.woundStamps.record(shot->impact,beforeHit,p.health,true);
        return;
    }
    if (shot) amount *= harm(part) * vest;
    if (shot && p.rag) rags->strike(p.rag, shot->bone, shot->at, glm::normalize(impulse) * (2.6f * force));
    if (p.state == Ped::Dead && !p.upright) { if (!shot) p.kick += impulse * (glm::length(impulse) < 2.f ? 0.08f : 0.35f); return; }
    const bool wasUp = p.state != Ped::Down;
    const int side = shot && shot->side < 0 ? 1 : 0; // 0 left
    if (shot && !head && vest == 1.f) { p.bleed = std::min(6.f, p.bleed + bleeds(part) * std::min(1.f, force)); p.pain = std::min(0.7f, p.pain + 0.22f + 0.2f * std::min(1.f, force)); }
    if (wasUp) {
        const float bulk = p.swat ? 0.55f : 1.f;
        const vec3 b = inv * impulse / std::max(glm::length(impulse), 0.01f);
        if (!shot) p.unsteady = std::min(0.95f, p.unsteady + amount * 0.006f * bulk);
        else {
            static const float LEGS[] = {0, 0, 0.14f, 0.26f, 0.34f, 0.34f, 0.08f, 0.40f, 0.34f}, PUSH[] = {1, 1, 1.2f, 1.6f, 1.2f, 1.3f, 0.6f, 0.6f, 0.35f};
            p.unsteady = std::min(0.95f, p.unsteady + LEGS[part] * std::min(force, 1.2f) * bulk);
            stagger(p, flat * PUSH[part] * 1.45f);
            // the part itself goes with the bullet
            Jolts& j = p.pose.jolts; const vec3 turn = glm::cross(shot->lever, b) * (force * bulk);
            switch (part) {
            case Head: case Neck: j.knock(Jolts::Head, turn * 110.f); break;
            case Arm: j.knock(side ? Jolts::ArmR : Jolts::ArmL, turn * 70.f); j.knock(Jolts::Chest, vec3(0, turn.y * 6.f, 0)); break;
            case Thigh: case Shin: j.knock(side ? Jolts::LegR : Jolts::LegL, turn * 26.f); break;
            case Shoulder: j.knock(Jolts::Chest, turn * 52.f); j.knock(side ? Jolts::ArmR : Jolts::ArmL, glm::cross(vec3(0, -0.2f, 0), b) * (45.f * force * bulk)); break;
            default: j.knock(Jolts::Chest, turn * (part == Hips ? 14.f : 46.f)); break;
            }
            float into = (inv * flat).z > 0 ? 1.f : -1.f, wide = part == Shoulder || part == Arm ? 1.f : 0.6f;
            p.spin += -shot->side * into * 2.2f * wide * bulk; p.pose.hitTwist = -shot->side * into * wide;
            if (part == Arm || part == Shoulder) { p.torn = std::min(1.f, p.torn + 0.6f * std::min(1.f, force)); p.numb[side] = std::max(p.numb[side], (part == Arm ? rng.range(3.f, 5.f) : rng.range(1.4f, 2.4f)) * (p.weapon ? 1.f : 5.f)); if (side == 1) p.fireTimer = std::max(p.fireTimer, p.numb[1]); }
            if (part == Chest) p.breath = std::max(p.breath, rng.range(1.2f, 2.2f));
            if (leg(part)) p.lame[side] = std::min(1.f, p.lame[side] + (part == Thigh ? 0.75f : 0.6f) * std::min(1.f, force));
        }
        if (amount > 8.f || (shot && force > 0.3f)) {
            if (shot && !head) {
                p.pose.woundAt = leg(part) || part == Hips ? 3 : part == Belly ? 0 : part == Chest ? 1 : part == Shoulder ? 2 : 4;
                p.pose.woundSide = leg(part) || part == Arm ? (side ? -1.f : 1.f) : shot->side;
            } else if (!shot && p.hurt <= 0) { p.pose.woundAt = (uint8_t)rng.irange(0, 1); p.pose.woundSide = rng.range(-1.f, 1.f); }
            if (p.pose.wound < 0.1f) p.hurtIn = rng.range(0.10f, 0.20f);
            p.hurt = 1.f;
        }
    }
    p.pose.hit = shot ? 0.45f : 1.f; // the rest is in the jolts
    if (static const bool trace = getenv("BK_PED_TRACE") != nullptr; trace && shot) {
        static const char* NAME[] = {"head", "neck", "shoulder", "chest", "belly", "hips", "arm", "thigh", "shin"};
        LOGI("shot %u in the %s (%s), %.0f of %.0f, bleeding %.1f", p.id, NAME[part], side ? "right" : "left", amount, p.health, p.bleed);
    }
    if (p.state == Ped::Dead) { // on their last legs and hit again
        if (head || leg(part) || glm::length(impulse) > 6.5f) { p.lights = p.lights || head; topple(p, flat * 0.6f); }
        return;
    }
    p.health -= amount;
    if(shot)p.woundStamps.record(shot->impact,beforeHit,p.health,vest<1.f);
    p.fireTimer = std::max(p.fireTimer, p.swat ? 0.08f : shot ? 0.35f : 0.15f); // staggered: the next shot has to wait
    auto struck = [&] { if (shot) { p.struck = true; p.struckBone = shot->bone; p.struckAt = shot->at; p.struckBy = glm::normalize(impulse) * (2.6f * force); } };
    if (p.state == Ped::Down && p.health > 0) {
        if (p.rise && amount > 0) p.timer = 0; // interrupt the get-up on the next update
        p.stayDown = std::max(p.stayDown, p.timer + 2.f);
        if (!shot) p.kick += impulse * 0.35f; else if (!p.rag) struck(); else rags->hurtAt(p.rag, shot->bone, 4.f);
        return;
    }
    if (p.health <= 0 || (!shot && (amount > 75.f || glm::length(impulse) > 6.5f))) {
        // blasts and cars bowl people over. A bullet has to take their legs first (reel), even one that kills, unless it was the head
        if (wasUp) { p.fallYaw = std::atan2(impulse.x, impulse.z); p.vel = p.vel * 0.7f + vec3(0, std::max(impulse.y * 0.3f, 0.f), 0); }
        const bool walks = shot && wasUp && !head && !leg(part) && p.health <= 0 && p.diveT < 0 && glm::length(impulse) < 4.f && rng.chance(0.25f); // most go down where the bullet sends them
        if (p.health <= 0) died(p); else { p.state = Ped::Down; p.timer = 0; }
        if (walks) { p.upright = true; p.vel = vec3(0); p.unsteady = rng.range(0.15f, 0.55f); } // how many steps they have left in them
        else {
            p.lights = head; if (wasUp) struck();
            p.kick += shot ? impulse * (head ? 0.7f : 1.9f) : impulse; falls.push_back(p.pos);
            p.balance.stop();
            p.diveT = -1; p.dive = 0; p.pose.crouch = 0; p.crouch = 0;
        }
    } else {
        const float moving = glm::length(vec2(p.vel.x, p.vel.z)) * (p.state == Ped::Flee ? 1.f : 0.8f);
        const bool legGoes = shot && leg(part) && p.diveT < 0 && force > 0.35f && rng.chance(p.swat ? 0.35f : part == Thigh || moving > 2.4f || std::min(p.lame[0], p.lame[1]) > 0.3f ? 1.f : 0.85f);
        const bool doubles = shot && part == Belly && vest == 1.f && p.diveT < 0 && force > 0.5f && rng.chance(p.cop || p.gang || p.hostile ? 0.4f : 0.8f);
        const bool drops = shot && !legGoes && !doubles && !p.cop && !p.gang && !p.hostile && vest == 1.f && p.diveT < 0 && force > 0.5f && (part == Chest || part == Hips || part == Shoulder) && rng.chance(part == Shoulder ? 0.35f : 0.7f); // nobody off the street shrugs that off
        startFlee(p, p.pos - impulse);
        if (legGoes || doubles || drops) { // the leg goes from under them: down over it, with whatever speed they had
            const vec3 v = legGoes ? vec3(std::sin(p.yaw), 0, std::cos(p.yaw)) * std::min(moving, 5.f) * 0.8f + flat * 0.4f : flat * 0.3f + vec3(std::sin(p.yaw), 0, std::cos(p.yaw)) * 0.7f;
            topple(p, v); struck();
            p.stayDown = rng.range(4.2f, 6.8f) + 2.f * std::min(p.lame[0], p.lame[1]);
            if (legGoes && !p.cop && !p.gang && (std::min(p.lame[0], p.lame[1]) > 0.3f || rng.chance(0.3f))) p.stayDown = 1e6f; // that's it for them: down, holding it
        } else if (shot && leg(part)) p.pose.land = std::max(p.pose.land, 1.f); // it buckles and holds
        else if (shot && !p.cop && !p.gang) p.haltIn = std::min(p.haltIn, rng.range(0.5f, 1.4f)); // a few steps, then it catches up with them
        hurtNow.push_back(p.id);
    }
    alarm(p.pos, 30.f);
}

// By hand or foot. Nobody dies of it standing: they are knocked cold first, and only what is done to them on the ground kills.
bool PedSystem::blow(Ped& p, int kind, float side, vec3 dir, float dmg, bool fells) {
    if (p.state == Ped::Dead) { p.kick += dir * 1.2f; return false; }
    p.pose.reachK[0] = p.pose.reachK[1] = 0; if (p.pose.trait == 1 || p.pose.trait == 3) p.pose.trait = 0;
    if (p.state == Ped::Down) {
        p.health -= dmg; if (p.rise) p.timer = 0;
        p.stayDown = std::max(p.stayDown, p.timer + 3.5f); p.kick += dir * 0.9f + vec3(0, 0.35f, 0);
        if (p.rag) rags->hurtAt(p.rag, kind == ST_LOW ? B_HEAD : B_CHEST, 4.f);
        if (p.health <= 0) died(p);
        return false;
    }
    if (p.swat) dmg *= 0.55f;
    static const float PUSH[ST_COUNT] = {0, 0.45f, 0.95f, 0.85f, 0.60f, 0.90f, 2.10f, 1.90f, 0.8f, 0.7f, 1.0f}, DAZE[ST_COUNT] = {0, 0.40f, 0.70f, 0.95f, 0.95f, 1.35f, 0.80f, 1.35f, 0.8f, 0.8f, 1.30f};
    const bool head = kind == ST_JAB || kind == ST_CROSS || kind == ST_HOOK || kind == ST_LOW || kind == ST_WHIP;
    p.health -= dmg; p.unsteady = std::min(0.90f, p.unsteady + dmg * 0.012f); p.stun = std::max(p.stun, DAZE[kind]); p.pose.hit = 0.5f; p.pose.hitTwist = -side;
    p.fireTimer = std::max(p.fireTimer, p.stun); p.aiming = false; p.pose.reelFrom(kind, side); p.drive = vec3(0); p.combo = 0;
    if (!head) { p.pose.woundAt = 0; p.hurt = std::max(p.hurt, 0.8f); p.hurtIn = 0.05f; }
    const bool cold = p.health <= 0; if (cold) p.health = 14.f;
    if (cold || fells) {
        topple(p, dir * (kind == ST_KICK ? 2.6f : 1.7f) + vec3(dir.z, 0, -dir.x) * (side * (kind == ST_HOOK || kind == ST_WHIP ? 0.9f : 0.2f)));
        p.stayDown = cold ? rng.range(26.f, 40.f) : rng.range(2.8f, 4.6f); p.out = cold; p.lights = cold; falls.push_back(p.pos);
        if (cold) { p.hostile = p.squared = false; }
        return true;
    }
    stagger(p, (dir + vec3(dir.z, 0, -dir.x) * (kind == ST_HOOK || kind == ST_WHIP ? side * 0.45f : 0.f)) * PUSH[kind]);
    if (kind == ST_HOOK || kind == ST_WHIP) p.spin += -side * 1.1f;
    if (!p.hostile) { const bool w = p.witness; startFlee(p, p.pos - dir); p.witness = w; hurtNow.push_back(p.id); }
    return false;
}

// Knocked off balance: they have to keep stepping to stay up.
void PedSystem::stagger(Ped& p, vec3 v) {
    if (glm::length(v) < 0.05f) return;
    if (p.swat) v *= 0.6f;
    p.balance.shove(vec2(v.x, v.z));
    p.stumble = vec3(p.balance.v.x, 0, p.balance.v.y);
}

// Out of steps: over the way they were going, never straight down onto the knees.
static vec3 giveOut(const Ped& p) {
    const float l = glm::length(p.stumble); const vec3 way = l > 0.1f ? p.stumble / l : vec3(std::sin(p.yaw), 0, std::cos(p.yaw));
    return way * std::max(l, 1.35f);
}

// Past saving: over they go, awake or not.
// Nobody walks through anything: pushed out of what he is in, and along it if it is square in his way.
void PedSystem::keepOut(Ped& p, vec3 from, bool world_) {
    const float r = 0.27f;
    if (world_ && glm::length(vec2(p.pos.x, p.pos.z) - p.solidsAt) > 2.5f) {
        p.solidsAt = vec2(p.pos.x, p.pos.z); p.solids.clear(); const ChunkData* seen[9]; int n = 0;
        for (int o = 0; o < 9; o++) { // a building is filed under the middle of its block, which may be the next chunk
            const vec2 q = p.solidsAt + vec2(o % 3 - 1, o / 3 - 1) * (CHUNK_SIZE * 0.5f); if (std::fabs(q.x) >= WORLD_HALF || std::fabs(q.y) >= WORLD_HALF) continue;
            const ChunkData* c = &const_cast<WorldData*>(world)->chunkAt(q.x, q.y); if (std::find(seen, seen + n, c) != seen + n) continue; seen[n++] = c;
            for (const CollisionBox& b : c->boxes) if (glm::length(vec2(b.center.x, b.center.z) - p.solidsAt) < glm::length(vec2(b.half.x, b.half.z)) + 3.5f) p.solids.push_back(b);
        }
    }
    const vec3 step(p.pos.x - from.x, 0, p.pos.z - from.z); const float went = glm::length(step);
    auto out = [&](const CollisionBox& c, bool vehicle) {
        const vec3 up = c.rot * vec3(0, 1, 0); if (up.y < 0.8f) return;                    // a ramp, a leaning thing
        const float top = c.center.y + c.half.y, low = c.center.y - c.half.y;
        if (vehicle ? std::fabs(p.pos.y - c.center.y) > c.half.y + 1.f : top < p.pos.y + 0.45f || low > p.pos.y + 1.55f) return; // stepped over, or well overhead
        const vec3 l = glm::conjugate(c.rot) * (p.pos - c.center); const float px = c.half.x + r - std::fabs(l.x), pz = c.half.z + r - std::fabs(l.z);
        if (px <= 0 || pz <= 0) return;
        if (std::min(px, pz) > 0.9f) return;                                              // deep inside: he was put there
        const bool x = px < pz; vec3 push = x ? vec3(l.x >= 0 ? px : -px, 0, 0) : vec3(0, 0, l.z >= 0 ? pz : -pz);
        if (went > 1e-3f) { // walking square into it: along it, to the nearer end
            const vec3 d = glm::conjugate(c.rot) * step / went; const float into = x ? -d.x * (l.x >= 0 ? 1.f : -1.f) : -d.z * (l.z >= 0 ? 1.f : -1.f);
            if (into > 0.75f && (x ? c.half.z : c.half.x) < 3.f) { const float side = x ? (std::fabs(d.z) > 0.12f ? d.z : l.z) : (std::fabs(d.x) > 0.12f ? d.x : l.x), s = (side >= 0 ? 1.f : -1.f) * went * 0.8f; if (x) push.z += s; else push.x += s; }
        }
        push = c.rot * push; p.pos.x += push.x; p.pos.z += push.z;
    };
    for (int k = 0; k < 2; k++) { for (auto& c : cars) if (std::fabs(c.center.x - p.pos.x) < 8.f && std::fabs(c.center.z - p.pos.z) < 8.f) out(c, true); if (world_) for (auto& c : p.solids) out(c, false); }
}

void PedSystem::topple(Ped& p, vec3 v) {
    if (p.state != Ped::Dead) p.state = Ped::Down;
    p.upright = false; p.balance.stop(); p.unsteady = std::min(p.unsteady, 0.5f); p.spin = 0;
    p.timer = 0; p.vel = v; p.kick = v * 0.7f; p.stumble = vec3(0); p.wallK = 0;
    p.pose.crouch = p.crouch = 0; p.pose.reachK[0] = p.pose.reachK[1] = 0; p.diveT = -1; p.dive = 0; p.rise.reset();
    p.fallYaw = std::atan2(v.x, v.z);
    falls.push_back(p.pos);
}

bool PedSystem::reel(Ped& p, float dt) {
    Balance& b = p.balance;
    const vec3 way = glm::length(b.v) > 0.05f ? vec3(b.v.x, 0, b.v.y) / glm::length(b.v) : vec3(0, 0, 1);
    const float l = glm::length(b.v), ahead = glm::length(b.heading());
    RayHit block = phys->castRay(p.pos + vec3(0, 1.15f, 0), way, l > 0.5f ? 0.75f + ahead : 0.42f, true);
    RayHit low = l > 0.9f ? phys->castRay(p.pos + vec3(0, 0.38f, 0), way, 0.3f + ahead * 0.5f, true) : RayHit{};
    if (block.hit) { // a wall: hands against it, and it takes the speed out of them
        p.wall = block.point; p.wallK = std::min(1.f, p.wallK + dt * 7.f);
        if (glm::length(vec2(block.point.x - p.pos.x, block.point.z - p.pos.z)) < 0.42f) {
            if (p.state == Ped::Dead) return false; // slides down it
            b.stop();
        } else if (p.wallK > 0.9f) { float k = std::exp(-5.f * dt); b.v *= k; b.c *= k; }
    } else if (low.hit) return false; // something low across the shins
    else if (l > 0.7f) {
        vec3 foot = p.pos + way * (ahead + 0.15f);
        RayHit under = phys->castRay(foot + vec3(0, 0.7f, 0), vec3(0, -1, 0), 1.25f, true);
        if (!under.hit && world->heightAt(foot.x, foot.z) < p.pos.y - 0.55f) return false; // nothing to step on
    }
    const float legs = 1.f - p.unsteady; b.legs = legs;
    const int steps = b.steps;
    vec2 moved;
    Balance::Result r = b.update(dt, rng.range(-1.f, 1.f), p.state == Ped::Dead ? 0.15f : p.swat ? 0.03f : 0.06f, moved);
    p.unsteady = 1.f - b.legs;
    p.pos.x += moved.x; p.pos.z += moved.y;
    p.stumble = vec3(b.v.x, 0, b.v.y);
    static const bool trace = getenv("BK_PED_TRACE") != nullptr;
    if (trace && (b.steps != steps || r != Balance::Reeling)) LOGI("reel %u step %d legs %.2f speed %.2f %s%s", p.id, b.steps, b.legs, glm::length(b.v), r == Balance::Lost ? "lost" : r == Balance::Steady ? "steady" : "", p.state == Ped::Dead ? " (dying)" : "");
    if (r == Balance::Lost) return false;
    // leaning the way they are going, knees giving a little at every step
    vec3 h = glm::angleAxis(-p.yaw, vec3(0, 1, 0)) * vec3(b.heading().x, 0, b.heading().y);
    vec2 lean = vec2(h.x, h.z) * 1.7f; if (float k = glm::length(lean); k > 1.f) lean /= k;
    p.pose.shove += (lean - p.pose.shove) * expDecay(14.f, dt);
    if (b.steps != steps) p.pose.land = std::max(p.pose.land, 0.35f + 0.65f * (1.f - legs));
    float sp = glm::length(b.v);
    p.pose.stride = clampf(2.f * Balance::STEP * sp / strideLength(sp), 0.40f, 1.f);
    return r != Balance::Steady || p.state != Ped::Dead; // the dying don't get to stand still
}

void PedSystem::explosion(vec3 at, float radius, float dmg, const std::function<bool(vec3)>& sheltered) {
    for (size_t i = 0; i < peds.size(); i++) {
        vec3 d = peds[i].pos + vec3(0, 0.9f, 0) - at;
        float dist = glm::length(d);
        if (dist > radius) continue;
        float k = 1.f - dist / radius;
        vec3 dir = dist > 0.1f ? d / dist : vec3(0, 1, 0);
        if (sheltered(peds[i].pos + vec3(0, 1.1f, 0))) { damage((int)i, dmg * k * 0.12f, dir * 2.f * k); continue; } // a wall in between
        damage((int)i, dmg * std::min(1.f, k * 1.7f), dir * (2.5f + 4.5f * k) + vec3(0, 1.5f + 2.8f * k, 0)); // within half the reach nobody walks away
    }
    alarm(at, radius * 3.f);
}

int PedSystem::raycast(vec3 from, vec3 dir, float maxDist, body_hit::Hit& hit) const {
    int best = -1; hit = {}; hit.dist = maxDist;
    for (int pass = 0; pass < 2 && best < 0; pass++) // bodies on the ground don't shield the living
    for (size_t i = 0; i < peds.size(); i++) {
        const Ped& p = peds[i];
        if ((p.state == Ped::Dead && !p.upright) != (pass == 1)) continue;
        const vec3 rel = (p.rag ? p.body[0] : p.pos + vec3(0, 0.95f, 0)) - from; const float along = glm::dot(rel, dir), reach = 1.25f * p.scale;
        if (along < -reach || along > hit.dist + reach || glm::dot(rel, rel) - along * along > reach * reach) continue; // nowhere near
        BonePose bp; mat4 root; bones(p, bp, root);
        const mat4 inv = glm::inverse(root); const float s = glm::length(vec3(root[0]));
        body_hit::Hit h;
        if (!body_hit::cast(skeleton(p.outfit.female), bp, vec3(inv * vec4(from, 1)), glm::normalize(vec3(inv * vec4(dir, 0))), 0.085f, h)) continue;
        h.dist *= s;
        if (h.dist >= hit.dist) continue;
        hit = h; hit.ped = best = (int)i; hit.at = from + dir * h.dist;
        hit.impact.attackerPos=from; hit.impact.shotDir=dir; hit.impact.worldPos=hit.at;
    }
    return best;
}

int PedSystem::collectPickups(vec3 pp) {
    int got = 0;
    for (size_t i = 0; i < pickups.size();) {
        vec3 d = pickups[i].pos - pp;
        if (std::fabs(d.y) < 2.f && glm::length(vec2(d.x, d.z)) < 1.4f) { got += pickups[i].amount; pickups[i] = pickups.back(); pickups.pop_back(); }
        else i++;
    }
    return got;
}

void PedSystem::update(float dt, vec3 pp, vec3 ppVel, vec3 camPos, vec3 camFwd, bool onFoot, const std::vector<PedObstacle>& obs) {
    streetVoice.line=nullptr;
    streetVoice.cooldown=std::max(0.f,streetVoice.cooldown-dt);
    auto respond=[&](const Ped& p,nightlife::Incident event){
        if(streetVoice.cooldown>0)return;
        auto district=world->districtAt(p.pos.x,p.pos.z);
        auto zone=district==District::Brava||district==District::Beach||district==District::Keys?nightlife::Zone::Coast:
                  district==District::Industrial||district==District::Port?nightlife::Zone::Harbor:nightlife::Zone::Town;
        if(streetVoice.react(p.id,zone,event))streetSpeaker=p.pos;
    };
    killedThisFrame = 0;
    runOverByPlayer = runOverKilled = copsRunOver = 0;
    spawnTimer -= dt;
    if (spawnTimer <= 0) {
        spawnTimer = 0.3f;
        if ((int)peds.size() < maxPeds && !world->sidewalks.empty()) spawnAround(pp, camPos, camFwd);
    }
    for (auto& pk : pickups) pk.age += dt;
    pickups.erase(std::remove_if(pickups.begin(), pickups.end(), [&](const Pickup& k) { return k.age > 150.f || glm::length(k.pos - pp) > 250.f; }), pickups.end());

    for (auto& p : peds) {
        p.social.phone = false;
        p.pose.time += dt;
        p.transfer.tick(dt); p.dazed = std::max(0.f, p.dazed - dt);
        if (p.state != Ped::Police && (p.transfer.entering || (p.transfer.remaining > 0 && p.state != Ped::Flee))) p.transfer = {};
        p.runOver -= dt;
        wounded(p, dt);
        // ---- vehicles hitting peds
        if (!p.hung) for (auto& o : obs) {
            if(glm::length(o.vel)<2.5f)continue; // slow cues are perception only
            float relSpeed = glm::length(o.vel - p.vel);
            if (relSpeed < 2.5f) continue;
            vec3 rel = p.pos + vec3(0, 0.9f, 0) - o.pos;
            if (p.state != Ped::Down && p.state != Ped::Dead && p.diveT < 0 && !p.balance.on) { // about to be hit: turn to it, hands out
                vec2 ov(o.vel.x, o.vel.z), r2(rel.x, rel.z); float os = glm::length(ov); ov /= std::max(os, 0.1f);
                float gap = glm::dot(r2, ov) - o.half.z, lat = r2.x * ov.y - r2.y * ov.x;
                if(o.driven && !p.staff && !p.actor && ped_social::calm(p) &&
                   nightlife::closePass(os,gap,std::abs(lat)-o.half.x,rel.y))
                    respond(p,nightlife::Incident::ClosePass);
                if (os > 2.5f && gap > -0.3f && gap < 0.4f + os * 0.40f && std::fabs(lat) < o.half.x + 0.2f && std::fabs(rel.y) < 2.f) {
                    p.wallK = std::min(1.f, p.wallK + dt * 6.f);
                    p.wall = p.pos - vec3(ov.x, 0, ov.y) * clampf(gap, 0.30f, 0.55f) + vec3(0, 0.90f, 0);
                    p.yaw += wrapAngle(std::atan2(-ov.x, -ov.y) - p.yaw) * expDecay(9.f, dt);
                }
            }
            if (glm::length(rel) > glm::length(o.half) + 1.5f) continue;
            vec3 local = glm::conjugate(o.rot) * rel;
            vec3 lim = o.half + vec3(0.25f, 0.9f, 0.25f);
            if (std::fabs(local.x) > lim.x || std::fabs(local.y) > lim.y || std::fabs(local.z) > lim.z) continue;
            float spd = glm::length(o.vel);
            const bool braced = p.state != Ped::Down && p.state != Ped::Dead && spd < 6.8f && (p.runOver > 0 || (p.wallK > 0.45f && p.unsteady < 0.6f));
            if (braced && p.runOver <= 0) { // hands on the bonnet: shoved back, still standing if the legs are up to it
                vec3 dirC = o.vel / spd, aside = o.rot * vec3(local.x >= 0 ? 1.f : -1.f, 0, 0);
                p.runOver = 0.8f; p.health -= std::min(p.health - 1.f, (spd - 3.f) * 4.f); p.unsteady = std::min(0.9f, p.unsteady + 0.15f);
                stagger(p, dirC * (spd * 0.26f) + aside * 0.7f);
                if (o.driven && !p.gang) { runOverByPlayer++; if (p.cop) copsRunOver++; }
                p.threat = o.pos; alarm(p.pos, 18.f);
            }
            if (p.state != Ped::Down && p.state != Ped::Dead && spd < 4.f && p.runOver <= 0) { // a nudge costs a step or two
                p.runOver = 0.8f;
                stagger(p, o.vel * 0.18f + o.rot * vec3(local.x >= 0 ? 0.6f : -0.6f, 0, 0));
            }
            if ((spd < 4.f || braced) && p.state != Ped::Down && p.state != Ped::Dead) {
                // a nudge from a car at walking pace: stumble out of the way
                vec3 aside = o.rot * vec3(local.x >= 0 ? 1.f : -1.f, 0, 0);
                p.pos += vec3(aside.x, 0, aside.z) * std::min(lim.x - std::fabs(local.x) + 0.05f, 4.f * dt);
                continue;
            }
            bool wasUp = p.state != Ped::Down && p.state != Ped::Dead;
            if (!wasUp && p.runOver > 0) continue; // the ragdoll is already being pushed by the car itself
            p.runOver = 0.6f;
            static const bool trace = getenv("BK_PED_TRACE") != nullptr;
            if (trace && wasUp) LOGI("ped hit: state=%d ped speed %.1f car speed %.1f local=(%.1f,%.1f) at %.0f,%.0f onroad=%d", (int)p.state, glm::length(p.vel), spd, local.x, local.z, p.pos.x, p.pos.z, loopAt(vec2(p.pos.x, p.pos.z), 0.5f) < 0);
            vec3 push = o.vel * std::min(0.42f, 10.f / std::max(spd, 1.f)) + vec3(0, std::min(1.6f, spd * 0.06f), 0);
            vec3 side = rel; side.y = 0;
            if (glm::length(side) > 0.01f) push += glm::normalize(side) * 0.45f;
            if (wasUp) {
                p.fallYaw = p.yaw;
                p.state = Ped::Down;
                p.timer = 0;
                p.diveT = -1; p.dive = 0; p.pose.crouch = 0; p.crouch = 0;
            }
            if (wasUp || p.rise) {
                p.timer = 0;
                p.vel = push;
                p.kick = -0.45f * push;
            }
            float dmg = std::max(0.f, spd - 2.5f) * (wasUp ? 9.f : 2.f);
            p.health -= dmg;
            if (wasUp && o.driven && !p.gang) { runOverByPlayer++; if (p.cop) copsRunOver++; }
            if (p.health <= 0 && p.state != Ped::Dead) {
                p.state = Ped::Dead;
                killedThisFrame++;
                if (o.driven && !p.gang) runOverKilled++;
                if (p.hasCash) { pickups.push_back({p.pos + vec3(0, 0.3f, 0), rng.irange(5, 60)}); p.hasCash = false; }
            }
            if (wasUp) alarm(p.pos, 28.f);
        }

        if (p.state == Ped::Down || p.state == Ped::Dead) {
            if (p.upright) { // dead on their feet
                vec3 was = p.pos;
                p.pose.aim = std::max(0.f, p.pose.aim - dt * 5.f); p.pose.crouch = std::max(0.f, p.pose.crouch - dt * 5.f);
                p.pose.lookPitch += (-0.45f - p.pose.lookPitch) * expDecay(3.f, dt);
                p.unsteady = std::min(1.f, p.unsteady + dt * 0.12f);
                ouch(p, dt);
                if (reel(p, dt)) {
                    p.pos.y += (groundAt(p) - p.pos.y) * saturate(dt * 15.f);
                    vec3 mv = p.pos - was; mv.y = 0;
                    p.pose.advance(dt, mv / std::max(dt, 1e-4f), p.yaw);
                    continue;
                }
                topple(p, giveOut(p));
            }
            p.feet.reset(p.pose);
            p.pose.move = vec2(0); p.pose.speed = 0; p.pose.aim = 0; p.pose.airborne = 0;
            // Only an uninterrupted get-up can return to walking. Damage resets
            // the down timer, but retains the visible pose for the new ragdoll.
            bool resumePhysics = ped_recovery::needsBody(p.rag != 0, bool(p.rise), p.state == Ped::Dead, p.timer);
            p.timer += dt;
            if (resumePhysics) { // goes limp from whatever they were doing
                BonePose bp; p.pose.girth = girthOf(p.outfit);
                solveHuman(skeleton(p.outfit.female), p.pose, bp);
                blendRecovery(p, bp);
                p.rise.reset();
                keepOut(p, p.pos, false); // a body that starts inside a car is thrown out of it, over the roof
                quat q = glm::angleAxis(p.yaw, vec3(0, 1, 0));
                if (p.dive > 0) q = q * glm::angleAxis(p.dive * PI * 0.46f, vec3(1, 0, 0));
                vec3 from = p.pos + vec3(0, 0.03f + 0.16f * p.dive, 0);
                if (p.limp) { bp = *p.limp; p.limp.reset(); p.hung = true; }
                if (p.hung) { p.hung = false; from = vec3(p.hang[3]); q = glm::normalize(glm::quat_cast(glm::mat3(p.hang) / std::max(0.01f, p.scale))); p.pose.reachK[0] = p.pose.reachK[1] = 0; }
                p.rag = rags->spawn(bp, from, q, p.scale, p.outfit.female, p.vel + p.stumble, p.kick, p.state == Ped::Down, p.lights);
                if (p.struck && p.rag) { rags->strike(p.rag, p.struckBone, p.struckAt, p.struckBy); rags->hurtAt(p.rag, p.struckBone, 5.f); }
                p.struck = false; p.pose.jolts = {};
                p.stumble = vec3(0); p.balance.stop(); p.upright = false; p.pose.ground = 0; p.pose.stride = 1;
                p.kick = vec3(0); p.fall = 1;
            }
            if (p.rag) {
                if (glm::length(p.kick) > 0.1f) { rags->push(p.rag, p.kick); p.kick = vec3(0); }
                p.body[0] = rags->point(p.rag, B_PELVIS);
                p.body[1] = rags->point(p.rag, B_CHEST) + vec3(0, 0.05f, 0);
                p.body[2] = rags->point(p.rag, B_HEAD);
                p.vel = rags->velocity(p.rag);
                p.pos = vec3(p.body[0].x, p.body[0].y - 0.1f, p.body[0].z);
                p.pos.y = std::min(p.pos.y, groundAt(p) + 3.f);
                if (p.state == Ped::Down && p.timer > p.stayDown && rags->resting(p.rag)) {
                    if (p.bleed > 0.4f && p.health < 26.f) continue; // not getting up again
                    p.stayDown = 2.6f;
                    // up again: keep the pose they were lying in and blend out of it
                    auto from = std::make_shared<BonePose>();
                    rags->pose(p.rag, 1.f, *from);
                    riseFrom(*from, p.body[0], p.body[2], groundAt(p), p.scale, p.id & 1 ? 1.f : -1.f, p.pose, p.pos, p.yaw);
                    p.rise = from;
                    dropRag(p);
                    p.pose.hasYaw = false;
                }
            } else if (p.state == Ped::Down && p.rise) {
                p.vel = vec3(0);
                p.pos.y += (groundAt(p) - p.pos.y) * saturate(dt * 12.f);
                p.fall -= dt / ((p.cop || p.gang ? 1.6f : p.health < 50.f ? 2.6f : 2.1f) * (1.f + 0.6f * std::max(p.lame[0], p.lame[1])));
                risePose(p.pose, p.fall);
                if (p.fall <= 0) {
                    p.fall = 0; p.rise.reset(); p.pose.crouch = 0; p.pose.ground = 0; p.out = p.lights = false; p.stun = 0.6f; p.going = 0; p.unsteady = std::max(p.unsteady, 0.35f);
                    // on their feet before they are told to run: startFlee leaves people who are lying down alone
                    if (p.cop || p.gang || p.hostile || p.staff) p.state = Ped::Police; else { p.state = Ped::Walk; p.haltIn = rng.range(1.5f, 3.f); startFlee(p, p.threat); }
                }
            }
            continue;
        }

        if (p.state == Ped::Flee && p.transfer.remaining > 0) { p.vel = vec3(0); continue; } // still climbing out
        if (p.hung) continue;
        if (p.yields) { p.yields = false; cower(p, p.threat, 6.f); p.pose.handsUp = 1.f; }
        Ped* buddy = p.companion ? find(p.companion) : nullptr;
        bool chatting = false;
        auto steady = [](const Ped& w) { return glm::dot(w.stumble, w.stumble) <= 0.2f; };
        if (buddy && glm::length(buddy->pos - p.pos) <= 3.f && steady(p)) {
            // The other walker may already have dropped their link this frame.
            if (ped_social::calm(p)) {
                if (buddy->state == Ped::Down || buddy->state == Ped::Dead) startFlee(p, buddy->pos);
                else if (buddy->state == Ped::Flee || buddy->state == Ped::Cower) startFlee(p, buddy->threat);
            }
            if (!ped_social::together(p, *buddy) || !steady(*buddy)) buddy = nullptr;
        } else buddy = nullptr;
        if (!buddy) p.companion = 0;
        vec3 prev = p.pos; const float prevYaw = p.yaw;
        if (p.state != Ped::Cower && !p.staff && p.pose.handsUp > 0) { p.pose.handsUp = std::max(0.f, p.pose.handsUp - dt * 4.f); if (p.state != Ped::Police) p.pose.crouch = std::max(0.f, p.pose.crouch - dt * 4.f); }
        const vec2 feet(p.pos.x,p.pos.z);
        curb::Danger danger;
        if(!p.staff && (p.state==Ped::Walk || p.state==Ped::Cross || p.state==Ped::Flee)){
            vec2 path=p.state==Ped::Cross?p.target-feet:vec2(0);
            for(const auto& o:obs)
                danger.consider(feet-vec2(o.pos.x,o.pos.z),{o.vel.x,o.vel.z},o.half.x,o.half.z,p.pos.y-o.pos.y,path);
        }
        const auto* sidewalk=p.loop>=0 && p.loop<int(world->sidewalks.size())?&world->sidewalks[p.loop]:nullptr;
        bool sheltered=sidewalk && !sidewalk->sand && std::abs(sidewalk->y-p.pos.y)<2 &&
            glm::all(glm::greaterThanEqual(feet,sidewalk->mn-vec2(.9f))) &&
            glm::all(glm::lessThanEqual(feet,sidewalk->mx+vec2(.9f)));
        bool notice=false;
        if(sheltered && p.state==Ped::Walk && !p.staff && !p.cop){
            for(auto& o:obs){
                vec3 delta=p.pos-o.pos;
                float dist=glm::length(delta);
                if(dist<.05f || dist>13 || std::abs(delta.y)>2.6f)continue;
                vec3 dir=delta/dist;
                if(city::notice(dist,glm::dot(dir,o.rot*vec3(0,0,1)),glm::dot(dir,o.vel),o.light,o.horn,o.rev)){
                    notice=true;break;
                }
            }
        }
        if(p.state==Ped::Walk && (danger.active() || notice) && sheltered){
            vec2 inward=curb::wall(feet,sidewalk->mn,sidewalk->mx);
            vec2 dir=danger.active()?curb::dodge(danger.side,inward):inward;
            vec2 step=curb::confine(feet+dir*(hurtPace(p,4.f)*dt),feet,sidewalk->mn,sidewalk->mx);
            // A shop wall, bench or bollard can occupy the otherwise safe sidewalk.
            auto clearStep=[&](vec2 delta){
                float d=glm::length(delta);
                return d>.0001f && !phys->castRay(p.pos+vec3(0,.75f,0),
                    vec3(delta.x,0,delta.y)/d,d+.32f,true).hit;
            };
            if(!clearStep(step-feet)){
                const vec2 tangent(inward.y,-inward.x);
                step=feet;
                for(float sign:{1.f,-1.f}){
                    vec2 alt=curb::confine(feet+tangent*(sign*hurtPace(p,3.f)*dt),feet,sidewalk->mn,sidewalk->mx);
                    if(glm::dot(alt-feet,inward)>=0 && clearStep(alt-feet)){step=alt;break;}
                }
            }
            p.pos.x=step.x; p.pos.z=step.y;
            p.vel=(p.pos-prev)/std::max(dt,.0001f);
            p.companion=0; buddy=nullptr;
        } else if (p.state == Ped::Cower) {
            if(p.coverTime>0 && sheltered){
                vec2 off=p.shelter-feet;
                float dist=glm::length(off);
                if(dist>.05f){
                    vec3 dir(off.x/dist,0,off.y/dist);
                    if(!phys->castRay(p.pos+vec3(0,.8f,0),dir,.48f,true).hit)
                        p.pos+=dir*std::min(dist,dt*3.6f);
                }
                p.coverTime-=dt;
            }
            // rooted to the spot: hands up facing the gun, or down low if it's further off; on the phone if they're calling it in
            p.panic -= dt;
            vec3 to = p.threat - p.pos;
            float d = glm::length(vec2(to.x, to.z));
            bool phone = p.calling >= 0, close = d < 9.f;
            float up = phone ? 0.f : 1.f, low = phone ? 0.f : close ? 0.15f : 0.85f;
            p.pose.handsUp += (up - p.pose.handsUp) * expDecay(5.f, dt);
            p.pose.crouch += (low - p.pose.crouch) * expDecay(4.f, dt);
            if (d > 0.3f) p.yaw += wrapAngle(std::atan2(to.x, to.z) + (phone ? PI : 0.f) - p.yaw) * expDecay(4.5f, dt);
            float g = groundAt(p);
            p.pos.y += (g - p.pos.y) * saturate(dt * 15.f);
            p.vel = vec3(0);
            if (phone && std::max(p.lame[0], p.lame[1]) < 0.15f) { // on the phone and walking, away from it all
                const vec3 ahead(std::sin(p.yaw), 0, std::cos(p.yaw));
                p.going += clampf(hurtPace(p, 1.7f) - p.going, -6.f * dt, 2.5f * dt);
                if (!phys->castRay(p.pos + vec3(0, 1.f, 0), ahead, 1.1f, true).hit) { p.pos += ahead * (p.going * dt); p.vel = ahead * p.going; }
            } else p.going = 0;
            if (p.panic <= 0) { bool w = p.witness; startFlee(p, p.threat); p.witness = w; }
        } else if (p.state == Ped::Police) {
            // move toward the goal the police logic set, steering around walls
            vec3 to = p.goal - p.pos; to.y = 0;
            float d = glm::length(to);
            float spd = p.copMove == 1 ? pace::COP_RUN : (p.copMove == 2 ? pace::COP_WALK : (p.copMove == 3 ? pace::COP_SPRINT : p.copMove == 4 ? pace::COP_PRESS : 0.f));
            spd = hurtPace(p, spd);
            if (p.diveT >= 0) {
                // tackle: a flat lunge, a slide along the ground, then back up
                p.diveT += dt;
                p.dive = p.diveT < 1.5f ? std::min(1.f, p.diveT / 0.22f) : std::max(0.f, 1.f - (p.diveT - 1.5f) / 0.45f);
                if (p.diveT > 0.4f) { p.vel.x *= std::exp(-6.f * dt); p.vel.z *= std::exp(-6.f * dt); }
                vec3 hv(p.vel.x, 0, p.vel.z);
                if (glm::length(hv) > 0.5f) {
                    RayHit w = phys->castRay(p.pos + vec3(0, 0.5f, 0), glm::normalize(hv), glm::length(hv) * dt + 0.4f, true);
                    if (w.hit) { p.vel.x = p.vel.z = 0; }
                }
                p.pos += vec3(p.vel.x, 0, p.vel.z) * dt;
                if (p.diveT > 1.95f) { p.diveT = -1; p.dive = 0; }
                spd = 0;
            }
            if (p.diveT >= 0) p.going = 0;
            else if (p.going < 0.1f) p.heading = p.yaw;
            const bool under = spd > 0 && d > 0.6f; const float whole = d;
            if (under) {
                // straight there if nothing is in the way, otherwise along a path round it
                p.repath -= dt;
                if (p.staff) { p.path.clear(); p.probe = 1.f; } // indoors, on a route laid by hand: the grid is too coarse for doorways
                else if (p.repath <= 0) {
                    p.repath = rng.range(0.6f, 1.0f);
                    vec3 eye = p.pos + vec3(0, 0.9f, 0);
                    bool direct = !phys->castRay(eye, to / d, std::min(d, 90.f), true).hit &&
                                  footnav::clearOf(cars, vec2(p.pos.x, p.pos.z), vec2(p.goal.x, p.goal.z), p.pos.y);
                    p.path.clear(); p.pathAt = 0;
                    if (!direct) footnav::path(*world, cars, p.pos, p.goal, p.path);
                }
                vec3 dir = to / d;
                bool arrived = false;
                if (!p.path.empty()) {
                    while (p.pathAt < p.path.size() && glm::length(p.path[p.pathAt] - vec2(p.pos.x, p.pos.z)) < 0.45f) p.pathAt++;
                    if (p.pathAt < p.path.size()) {
                        vec2 q = p.path[p.pathAt] - vec2(p.pos.x, p.pos.z);
                        d = glm::length(q); dir = vec3(q.x, 0, q.y) / std::max(d, 1e-3f);
                    } else arrived = true; // as close as he can get
                }
                p.probe -= dt;
                if (p.probe <= 0 && p.path.empty()) {
                    p.probe = 0.2f;
                    RayHit w = phys->castRay(p.pos + vec3(0, 1.0f, 0), dir, 1.8f, true);
                    if (w.hit) {
                        // no path yet: slide along the wall, on the side that points more toward the goal
                        vec3 n(w.normal.x, 0, w.normal.z);
                        if (glm::length(n) > 0.1f) {
                            n = glm::normalize(n);
                            vec3 t1(-n.z, 0, n.x);
                            p.vel = (glm::dot(t1, dir) >= 0 ? t1 : -t1) * spd;
                            p.timer = 0.6f; // keep sliding for a moment
                        }
                    }
                }
                if (!p.path.empty()) p.timer = 0;
                p.timer -= dt;
                vec3 mv = p.timer > 0 ? vec3(p.vel.x, 0, p.vel.z) : dir * spd;
                if (glm::length(mv) > 0.01f) mv = glm::normalize(mv) * std::min(spd, d / std::max(dt, 1e-4f));
                // Weight: up to speed over a second and a half, round in an arc, slower through a sharp turn, easing off as they get there.
                float off = 0; const float l = glm::length(mv);
                if (l > 0.01f && !arrived) {
                    const float to_ = std::atan2(mv.x, mv.z); off = wrapAngle(to_ - p.heading);
                    if (p.timer > 0 || p.going < 0.4f) { p.heading = to_; off = 0; } else p.heading += clampf(off, -pace::COP_TURN * dt, pace::COP_TURN * dt);
                }
                const float aim_ = arrived ? 0.f : std::min({spd, std::sqrt(2.f * 4.f * std::max(0.f, whole - 0.45f)) + 0.5f, spd * (1.f - 0.8f * saturate((std::fabs(off) - 0.5f) / 1.2f))});
                p.going += clampf(aim_ - p.going, -pace::COP_STOP * dt, pace::COP_OFF * dt);
                p.pos += vec3(std::sin(p.heading), 0, std::cos(p.heading)) * std::min(p.going * dt, d);
            } else if (p.going > 0) { // and a step or two to pull up
                p.going = std::max(0.f, p.going - pace::COP_STOP * dt);
                const vec3 on(std::sin(p.heading), 0, std::cos(p.heading));
                if (p.going > 0.3f && phys->castRay(p.pos + vec3(0, 0.9f, 0), on, 0.55f, true).hit) p.going = 0;
                p.pos += on * (p.going * dt);
            }
            if (const float l = glm::length(p.drive); l > 0.05f && !phys->castRay(p.pos + vec3(0, 0.9f, 0), p.drive / l, 0.45f, true).hit) p.pos += vec3(p.drive.x, 0, p.drive.z) * dt;
            float g = groundAt(p);
            p.pos.y += (g - p.pos.y) * saturate(dt * 15.f);
            if (p.diveT < 0) p.vel = (p.pos - prev) / std::max(dt, 1e-4f);
            p.pose.crouch += (p.crouch - p.pose.crouch) * saturate(dt * 4.5f);
            p.pose.aim += ((p.aiming && p.numb[1] <= 0 && p.breath <= 0.6f ? 1.f : 0.f) - p.pose.aim) * saturate(dt * 4.5f);
            p.pose.weapon = p.weapon;
            p.pose.twoHanded = p.weapon == 2 || p.weapon == 4;
            { vec3 t = pp - p.pos; p.pose.aimPitch = clampf(std::atan2(t.y, std::max(glm::length(vec2(t.x, t.z)), 0.5f)), -0.7f, 0.7f); }
            if (p.aiming || p.squared) p.yaw += clampf(wrapAngle(p.aimYaw - p.yaw) * expDecay(8.f, dt), -pace::BODY_TURN * dt, pace::BODY_TURN * dt);
        } else if (p.state == Ped::Flee) {
            p.panic -= dt; p.fledFor += dt;
            p.probe -= dt;
            if (p.probe <= 0) {
                p.probe = 0.15f;
                vec3 hv(p.vel.x, 0, p.vel.z);
                if (glm::length(hv) > 0.1f) {
                    RayHit w = phys->castRay(p.pos + vec3(0, 1.0f, 0), glm::normalize(hv), 2.2f, true);
                    if (w.hit) {
                        float turn = (rng.chance(0.5f) ? 1.f : -1.f) * rng.range(1.0f, 2.0f);
                        vec3 left = glm::angleAxis(turn, vec3(0, 1, 0)) * p.vel;
                        vec3 right = glm::angleAxis(-turn, vec3(0, 1, 0)) * p.vel;
                        p.vel = glm::dot(left-right,p.pos-p.threat) >= 0 ? left : right;
                    }
                }
            }
            if(danger.active()){
                vec2 dir=danger.side;
                if(sheltered)dir=curb::dodge(dir,curb::wall(feet,sidewalk->mn,sidewalk->mx));
                else {
                    float best=24.f;
                    for(const auto& l:world->sidewalks){
                        if(l.sand || std::abs(l.y-p.pos.y)>2)continue;
                        vec2 to=glm::clamp(feet,l.mn,l.mx)-feet;
                        float dist=glm::length(to);
                        if(dist<best && dist>.01f){best=dist;dir=glm::dot(to,danger.side)<0?-danger.side:danger.side;}
                    }
                }
                p.vel=vec3(dir.x,0,dir.y)*pace::FLEE_HIGH;
            }
            float full = glm::length(vec2(p.vel.x, p.vel.z)), top = hurtPace(p, full); // up to speed over a second or so
            p.going += clampf(top - p.going, -8.f * dt, pace::FLEE_OFF * dt);
            if (const bool legs = std::max(p.lame[0], p.lame[1]) > 0.15f; legs || p.pain > 0.2f) { // can't keep it up: stop, hold it, go on
                p.dragged += dt;
                if (p.halt > 0) { p.halt -= dt; if (p.halt <= 0) p.haltIn = legs ? rng.range(2.2f, 4.2f) : rng.range(4.f, 7.f); }
                else if ((p.haltIn -= dt) <= 0) p.halt = legs ? rng.range(1.3f, 2.6f) : rng.range(0.9f, 1.8f);
                if (legs && p.halt > 0 && p.dragged > 9.f + (p.id % 9)) { // and then they can't go on
                    topple(p, vec3(std::sin(p.yaw), 0, std::cos(p.yaw)) * 0.6f);
                    p.struck = true; p.struckBone = p.lame[1] > p.lame[0] ? B_THIGH_R : B_THIGH_L; p.struckBy = vec3(0); p.struckAt = p.pos + vec3(0, 0.6f, 0);
                    p.stayDown = 1e6f; continue;
                }
                p.panic = std::max(p.panic, legs ? 1.f : 0.f);
            }
            if (full > 0.1f) p.pos += vec3(p.vel.x, 0, p.vel.z) * (p.going / full * dt);
            if(sheltered){
                vec2 next=curb::confine({p.pos.x,p.pos.z},feet,sidewalk->mn,sidewalk->mx);
                if(!danger.active() && (next.x!=p.pos.x || next.y!=p.pos.z)){
                    auto n=curb::wall(feet,sidewalk->mn,sidewalk->mx);
                    vec2 tangent(-n.y,n.x);
                    if(glm::dot(tangent,vec2(p.vel.x,p.vel.z))<0)tangent=-tangent;
                    p.vel=vec3(tangent.x,0,tangent.y)*full;
                }
                p.pos.x=next.x;p.pos.z=next.y;
            }
            float g = groundAt(p);
            p.pos.y += (g - p.pos.y) * saturate(dt * 15.f);
            if (p.panic <= 0) {
                int li = loopAt(vec2(p.pos.x, p.pos.z), 25.f);
                if (li >= 0) {
                    p.loop = li;
                    const SidewalkLoop& l = world->sidewalks[li];
                    int best = 0; float bd = 1e9f;
                    for (int k = 0; k < 4; k++) { float d = glm::length(cornerPos(l, k) - vec2(p.pos.x, p.pos.z)); if (d < bd) { bd = d; best = k; } }
                    // walk back to the nearest corner of a block, then carry on around it
                    p.corner = best; p.target = cornerPos(l, best, p.laneOff);
                    p.dir = rng.chance(0.5f) ? 1 : -1;
                    p.state = Ped::Walk;
                } else p.panic = 3.f;
            }
        } else {
            vec2 here(p.pos.x, p.pos.z);
            vec2 to = p.target - here;
            float d = glm::length(to);
            if (d < 0.35f) { buddy = nullptr; p.companion = 0; nextTarget(p); }
            else {
                float pace = p.speed;
                if ((buddy || p.social.phoneUser) && ped_social::calm(p) && steady(p)) {
                    auto clear = [&](const Ped& w) {
                        vec2 start = cornerPos(world->sidewalks[w.loop], w.corner - w.dir, w.laneOff);
                        vec2 edge = w.target - start, offset = vec2(w.pos.x, w.pos.z) - start;
                        float len = glm::length(edge);
                        return len > 8.f && ped_social::room(glm::dot(offset, edge) / len, len,
                            (offset.x * edge.y - offset.y * edge.x) / len);
                    };
                    chatting = p.social.tick(dt, buddy != nullptr, clear(p) && (!buddy || clear(*buddy)));
                    if (buddy) {
                        vec2 delta(buddy->pos.x - p.pos.x, buddy->pos.z - p.pos.z);
                        pace = ped_social::pace(p.speed, glm::dot(delta, to / d));
                        if (chatting && p.going < 0.2f)
                            p.yaw += wrapAngle(std::atan2(delta.x, delta.y) - p.yaw) * expDecay(5.f, dt);
                    }
                    // Keep normal phone users moving on clear stretches. Only
                    // pause for paired chat or a short sheltered call.
                    if (chatting || (p.social.phone && sheltered && p.id%5==0)) pace = 0;
                    else if(p.social.phone)pace*=.85f;
                }
                if(p.state==Ped::Walk){
                    pace*=1.f+.16f*rain+(afterDark?.05f:0.f);
                    p.revisit-=dt;
                    if(p.revisit<=0 && sheltered && rain<.45f && !afterDark){
                        p.revisit=9;
                        for(auto& l:world->landmarks)if(l.enterable && isShop(l.type) && glm::length(l.pos-p.pos)<6){
                            p.browse=2.f+(p.id%3);
                            p.yaw=std::atan2(l.pos.x-p.pos.x,l.pos.z-p.pos.z);break;
                        }
                    }
                    if(p.browse>0){p.browse-=dt;pace=0;}
                }
                bool held = false;
                if (p.state == Ped::Cross && p.waitNode >= 0) {
                    Signal s = world->signalAt(p.waitNode, p.waitDir, clock);
                    if (s.walk) { p.waitNode = -1; p.crossing = true; }
                    else { held = true; pace = 0; p.yaw += wrapAngle(std::atan2(p.waitDir.x, p.waitDir.y) - p.yaw) * expDecay(5.f, dt); }
                }
                if (p.state != Ped::Cross) p.crossing = false;
                if (p.crossing) pace = clampf(pace * 1.12f, 1.35f, std::max(1.6f, pace)); // the lights won't wait
                if(p.state==Ped::Cross){
                    if(p.scan>0 && glm::length(here-p.crossStart)<.65f){
                        p.scan-=dt;held=true;p.crossing=false;pace=p.going=0;
                        p.yaw=std::atan2(to.x,to.y)+(p.scan>.32f?1.f:-1.f);
                    }
                    if(danger.active() && !p.rushing){
                        if(glm::length(here-p.crossStart)<.65f){
                            held=true; p.crossing=false; p.going=pace=0;
                        }else{
                            if(p.originLoop>=0 && curb::retreat(here,p.crossStart,p.target)){
                                p.loop=p.originLoop;p.corner=p.originCorner;p.dir=-p.originDir;
                                p.target=p.crossStart;to=p.target-here;d=glm::length(to);
                            }
                            p.rushing=true;p.waitNode=-1;
                        }
                    }
                    if(p.rushing){pace=4.5f;p.crossing=true;}
                    if(held)p.going=0;
                }
                pace = hurtPace(p, pace); if (p.pain > 0.2f) pace = std::min(pace, 1.f);
                if(p.state==Ped::Cross && p.rushing)p.going=pace;
                p.going += clampf(pace - p.going, -4.f * dt, 2.2f * dt);
                if (glm::dot(p.stumble, p.stumble) > 0.2f || p.wallK > 0.3f) p.going = 0;
                vec2 step = to / d * std::min(d, p.going * dt);
                p.pos.x += step.x; p.pos.z += step.y;
            }
            float g = p.state == Ped::Cross ? world->heightAt(p.pos.x, p.pos.z) + 0.04f : world->sidewalks[p.loop].sand ? world->heightAt(p.pos.x, p.pos.z) : world->sidewalks[p.loop].y;
            if (p.state == Ped::Cross) g = std::max(g, groundAt(p));
            p.pos.y += (g - p.pos.y) * saturate(dt * 12.f);
            p.vel = (p.pos - prev) / std::max(dt, 1e-4f);
        }
        // out of any car he has ended up inside
        const bool heeds = !p.staff; // indoors the routes are laid by hand
        keepOut(p, prev, heeds);
        if(p.recoilStep>0){
            if(sheltered&&ped_social::calm(p)&&!p.crossing&&!p.actor&&!p.staff){
                vec2 delta=p.recoilDir*(std::min(p.recoilStep,dt)*.85f);
                vec2 q=vec2(p.pos.x,p.pos.z)+delta;
                if(glm::all(glm::greaterThanEqual(q,sidewalk->mn))&&glm::all(glm::lessThanEqual(q,sidewalk->mx))){
                    p.pos.x=q.x;p.pos.z=q.y;
                }
                p.recoilStep=std::max(0.f,p.recoilStep-dt);
            }else p.recoilStep=0;
        }
        // separation from other peds and the player
        if (onFoot && ped_recovery::sameLevel(p.pos.y, pp.y)) {
            vec2 d(p.pos.x - pp.x, p.pos.z - pp.z);
            float l = glm::length(d);
            if (l < 0.72f && l > 0.01f && glm::dot(p.stumble, p.stumble) < 0.3f) { // barged into: a stumble, or flat on their back if he was sprinting
                float in = (d.x * ppVel.x + d.y * ppVel.z) / l;
                if(nightlife::soft(in)&&ped_social::calm(p)&&!p.actor&&!p.staff&&!p.crossing&&p.recoilStep<=0&&streetVoice.cooldown<=0){
                    respond(p,nightlife::Incident::Brush);
                    p.recoilStep=.28f;p.recoilDir=d/l;
                    p.social.phone=false;
                }
                if (in > 2.8f) {
                    vec3 away = vec3(d.x / l, 0, d.y / l) * (in * 0.42f);
                    if (in > 5.f && !p.swat && rng.chance(0.4f)) { p.threat = pp; topple(p, away); continue; }
                    stagger(p, away);
                }
            }
            if (l < 0.6f && l > 0.01f) { p.pos.x += d.x / l * (0.6f - l); p.pos.z += d.y / l * (0.6f - l); }
        }
        if (p.balance.on && p.diveT < 0) { // the feet have only one thing to do
            p.pos.x = prev.x; p.pos.z = prev.z; p.yaw = prevYaw; p.going = 0;
            if (!reel(p, dt)) { topple(p, giveOut(p)); continue; }
        } else { p.balance.stop(); p.stumble = vec3(0); p.pose.stride += (1.f - p.pose.stride) * expDecay(6.f, dt); }
        p.unsteady = std::max(0.f, p.unsteady - (p.balance.on ? 0.f : 0.14f) * dt);
        ouch(p, dt);
        p.stun = std::max(0.f, p.stun - dt); p.guardFor = std::max(0.f, p.guardFor - dt); p.pose.grabbed = std::max(0.f, p.pose.grabbed - dt * 3.5f);
        if (!p.hostile && !p.actor) { p.pose.wantFists = p.pose.wantBlock = 0; p.squared = false; p.drive = vec3(0); }
        if (p.wallK > 0) {
            if (!p.balance.on) p.wallK = std::max(0.f, p.wallK - dt * 1.6f);
            quat inv = glm::angleAxis(-p.yaw, vec3(0, 1, 0)); vec3 w = inv * (p.wall - p.pos) / p.scale;
            for (int i = 0; i < 2; i++) { p.pose.reach[i] = w + vec3(i ? -0.17f : 0.17f, 0.12f, 0); p.pose.reachK[i] = smoothstepf(0.25f, 1.f, p.wallK) * saturate((w.z / std::max(0.1f, glm::length(vec2(w.x, w.z))) - 0.1f) * 2.5f) * saturate(1.f + (i ? -w.x : w.x) * 3.5f); } // beside them: the near hand only
        }
        const bool offBalance = glm::dot(p.stumble, p.stumble) > 0.2f || p.wallK > 0.3f;
        vec3 mv = p.pos - prev; mv.y = 0;
        float hs = glm::length(mv) / std::max(dt, 1e-4f);
        if (hs > 0.2f && !offBalance && !(p.state == Ped::Police && (p.aiming || p.squared || p.diveT >= 0))) {
            float ty = std::atan2(mv.x, mv.z);
            p.yaw += clampf(wrapAngle(ty - p.yaw) * expDecay(8.f, dt), -pace::BODY_TURN * dt, pace::BODY_TURN * dt);
        }
        p.pose.dive = p.dive;
        p.pose.advance(dt, p.diveT >= 0 ? vec3(0) : mv / std::max(dt, 1e-4f), p.yaw);
        capture(p, glm::length(p.pos - pp), dt);
        if (p.balance.on || p.dive > 0 || glm::length(p.pos - pp) > 24.f) p.feet.reset(p.pose);
        else p.feet.step(skeleton(p.outfit.female), p.pose, p.pos, p.yaw, dt, p.scale);
        // people glance at whoever is close by
        vec3 tp = pp - p.pos;
        float td = glm::length(tp), want = 0, wantP = 0;
        if (td < 5.f && td > 0.4f && p.state != Ped::Flee && p.state != Ped::Cower) {
            float rel = wrapAngle(std::atan2(tp.x, tp.z) - p.yaw);
            if (std::fabs(rel) < 1.25f) { want = clampf(rel, -1.f, 1.f); wantP = 0; }
        }
        if (buddy && p.state == Ped::Walk && td > 1.8f &&
            (chatting || std::sin(p.social.phase * 1.3f + p.pose.seed) > 0.78f)) {
            vec3 delta = buddy->pos - p.pos;
            want = clampf(wrapAngle(std::atan2(delta.x, delta.z) - p.yaw), -0.85f, 0.85f);
            if (chatting && ((p.social.phase < 1.8f) == (p.id < buddy->id)))
                wantP = 0.10f * std::sin(p.social.phase * 9.f);
        }
        p.pose.heed += ((p.state == Ped::Police && p.actor && !p.staff ? 1.f : 0.f) - p.pose.heed) * expDecay(5.f, dt);
        if(p.social.phone&&ped_social::calm(p)&&p.id%2==0&&td>1.8f)wantP=-.36f;
        p.pose.lookYaw += (want - p.pose.lookYaw) * expDecay(3.5f, dt);
        p.pose.lookPitch += (wantP - p.pose.lookPitch) * expDecay(5.f, dt);
    }
    // ped–ped separation (cheap n^2; n is small)
    for (size_t i = 0; i < peds.size(); i++)
        for (size_t j = i + 1; j < peds.size(); j++) {
            Ped &a = peds[i], &b = peds[j];
            if (!a.alive() || !b.alive() || a.state == Ped::Down || b.state == Ped::Down) continue;
            if (!ped_recovery::sameLevel(a.pos.y, b.pos.y)) continue;
            vec2 d(a.pos.x - b.pos.x, a.pos.z - b.pos.z);
            float l = glm::length(d);
            // Give approaching walkers room before contact, including at crosswalks.
            if (l >= .55f && l < 2.4f &&
                (a.state == Ped::Walk || a.state == Ped::Cross) &&
                (b.state == Ped::Walk || b.state == Ped::Cross) &&
                a.companion != b.id && a.waitNode < 0 && b.waitNode < 0) {
                vec2 rel(a.vel.x-b.vel.x, a.vel.z-b.vel.z);
                float closing = -glm::dot(d,rel);
                if (closing > .1f) {
                    float t = closing / std::max(.01f,glm::dot(rel,rel));
                    if (t < .85f) {
                        vec2 side = glm::normalize(vec2(-rel.y,rel.x));
                        float gap = glm::dot(d,side);
                        float step = std::max(0.f,.83f-std::fabs(gap)) * std::min(.5f,dt*1.3f) * (1.f-t/.85f);
                        vec2 offset = side * (gap < 0 ? -step : step);
                        a.pos.x += offset.x; a.pos.z += offset.y;
                        b.pos.x -= offset.x; b.pos.z -= offset.y;
                    }
                }
            }
            if (l < 0.55f && l > 0.001f) {
                vec2 push = d / l * (0.55f - l) * 0.5f;
                // step sideways rather than straight back so walkers slip past each other
                vec2 sidev(-push.y, push.x);
                a.pos.x += push.x + sidev.x * 0.5f; a.pos.z += push.y + sidev.y * 0.5f;
                b.pos.x -= push.x + sidev.x * 0.5f; b.pos.z -= push.y + sidev.y * 0.5f;
            }
        }
    for (auto& p : peds) if (p.alive() && p.state != Ped::Down && p.transfer.remaining <= 0 && !p.hung) keepOut(p, p.pos, false); // and not pushed into them by each other
    if (static const bool tell = getenv("BK_SOLID") != nullptr; tell) { // debug: who stands in a car, in an open door, or went through a wall
        static std::map<uint32_t, vec3> was; static int seen = 0, inCar = 0, inDoor = 0, through = 0; static float say = 0;
        for (auto& p : peds) {
            if (!p.alive() || p.state == Ped::Down) { was.erase(p.id); continue; }
            const bool seat = p.transfer.remaining > 0; vec3 at = p.pos; if (seat) { BonePose bp; mat4 root; bones(p, bp, root); at = vec3(root * vec4(bp.b[B_PELVIS].p, 1)); at.y = p.pos.y; }
            seen++; bool car = false, door = false;
            for (auto& c : cars) { const vec3 l = glm::conjugate(c.rot) * (at - c.center); const bool d = c.half.x < 0.3f; if (std::fabs(p.pos.y - c.center.y) > c.half.y + 1.f) continue;
                if (std::fabs(l.x) < c.half.x + (d ? 0.12f : -0.10f) && std::fabs(l.z) < c.half.z + (d ? -0.05f : -0.10f)) (d ? door : car) = true; }
            if (car && !seat) { inCar++; } if (door) { inDoor++; static int told = 0; if (told++ % 10 == 0) LOGI("solid: %s %u in a door, seat %d entering %d state %d way %d tactic %d", p.cop ? "officer" : "somebody", p.id, seat, p.transfer.entering, (int)p.state, p.copMove, (int)p.tactic); }
            if (auto it = was.find(p.id); it != was.end() && !seat) { const vec3 d = at - it->second; const float l = glm::length(d); if (l > 0.02f && l < 2.f) if (const RayHit h = phys->castRay(it->second + vec3(0, 1.f, 0), d / l, l, true); h.hit) { through++; { std::string w; for (auto& c : p.solids) { const vec3 q = glm::conjugate(c.rot) * (h.point - c.center); if (std::fabs(q.x) < c.half.x + 0.05f && std::fabs(q.y) < c.half.y + 0.05f && std::fabs(q.z) < c.half.z + 0.05f) w += " box " + std::to_string(c.half.x) + " " + std::to_string(c.half.y) + " " + std::to_string(c.half.z); }
                LOGI("solid: hit at y %.2f, feet %.2f, ground %.2f", h.point.y, at.y, world->heightAt(at.x, at.z)); LOGI("solid: %s %u through a wall at %.1f %.1f state %d n %.1f %.1f %.1f%s", p.cop ? "officer" : "somebody", p.id, at.x, at.z, (int)p.state, h.normal.x, h.normal.y, h.normal.z, w.c_str()); } } }
            was[p.id] = at;
        }
        static std::map<uint32_t, vec3> fell; static float most = 0; static int falls = 0, high = 0; // BK_FELL: officers by an open door lose their feet; how far up does the body go?
        if (static const bool f = getenv("BK_FELL") != nullptr; f) for (auto& p : peds) {
            if (p.cop && p.alive() && p.state == Ped::Police && p.transfer.remaining <= 0 && rng.chance(0.4f * dt)) for (auto& c : cars) if (c.half.x < 0.3f && glm::length(vec2(p.pos.x - c.center.x, p.pos.z - c.center.z)) < 1.6f) { fell[p.id] = vec3(p.pos.y, 0, 0); topple(p, vec3(rng.range(-2.f, 2.f), 0, rng.range(-2.f, 2.f))); falls++; break; }
            if (auto it = fell.find(p.id); it != fell.end() && p.rag) { it->second.z += dt; const float up = rags->point(p.rag, B_PELVIS).y - it->second.x; it->second.y = std::max(it->second.y, up); if (up > most) most = up; if (it->second.z > 1.5f) { if (it->second.y > 1.25f) high++; fell.erase(it); } }
        }
        if (say + dt > 10.f && falls) LOGI("solid: %d falls by a door, hips at most %.2f m up, %d of them above 1.25 m", falls, most, high);
        static int near_ = 0, seats = 0, copsUp = 0; for (auto& p : peds) if (p.alive() && p.state != Ped::Down) { if (p.cop) copsUp++; if (p.transfer.remaining > 0) seats++; for (auto& c : cars) if (c.half.x < 0.3f && glm::length(vec2(p.pos.x - c.center.x, p.pos.z - c.center.z)) < 1.3f) { near_++;
            if (static int n = 0; p.cop && n++ % 20 == 0) { const vec3 l = glm::conjugate(c.rot) * (p.pos - c.center); LOGI("solid: officer %u by a door: %.2f across %.2f along (half %.2f), box y %.2f, up %.2f, seat %.2f", p.id, l.x, l.z, c.half.z, c.center.y - p.pos.y, (c.rot * vec3(0, 1, 0)).y, p.transfer.remaining); } } }
        if (say + dt > 10.f) LOGI("solid: %d by an open door, %d in seats, %d officers up", near_, seats, copsUp);
        if ((say += dt) > 10.f) { say = 0; LOGI("solid: %d looks, %d in a car, %d in an open door, %d through a wall", seen, inCar, inDoor, through); }
    }
    // despawn far / old bodies
    peds.erase(std::remove_if(peds.begin(), peds.end(), [&](Ped& p) {
        float d = glm::length(p.pos - pp);
        if (p.state != Ped::Cross) p.waitNode = -1;
        bool gone = d > (p.cop || p.gang ? 260.f : 145.f) || (p.state == Ped::Dead && p.timer > 90.f) || p.pos.y < -5.f;
        // Reclaim distant, unseen walkers before they fill the phone's pool.
        if (d > 98.f && spawnMin > 20.f && p.state == Ped::Walk && !p.cop && !p.gang &&
            !p.staff && !p.actor && !p.companion && ped_social::calm(p) &&
            glm::dot(p.pos - camPos, camFwd) < 0.f) gone = true;
        if (gone) dropRag(p);
        return gone;
    }), peds.end());
}

void PedSystem::render(Renderer& r, GpuMesh* cube, dvec3 cam, float alpha) const {
    vec3 c(cam);
    for (auto& p : peds) {
        float d = glm::length(p.pos - c);
        if (d > 160.f) continue;
        if ((p.state == Ped::Police || p.state == Ped::Flee) && p.transfer.remaining > 0) {
            p.transfer.draw(r, p.outfit, cam, p.scale);
            continue;
        }
        HumanPose pose = p.pose; pose.girth = girthOf(p.outfit);
        if (p.social.phone && ped_social::calm(p)) pose.trait = 1;
        pose.weapon = p.aiming || p.state == Ped::Police || (p.upright && (p.cop || p.gang || p.hostile)) ? p.weapon : 0;
        BonePose bp;
        if (p.rag && rags->pose(p.rag, alpha, bp)) {
            pose.weapon = 0;
            if (p.state == Ped::Dead) pose.time = -1.f; // eyes shut
            drawHumanPosed(r, glm::scale(mat4(1.f), vec3(rags->scale(p.rag))), bp, pose, p.outfit, cam);
        } else {
            mat4 root = glm::rotate(glm::translate(mat4(1.f), p.pos), p.yaw, vec3(0, 1, 0));
            if (p.dive > 0) root = glm::rotate(glm::translate(root, vec3(0, 0.16f * p.dive, 0)), p.dive * PI * 0.46f, vec3(1, 0, 0));
            root = glm::scale(root, vec3(p.scale)); if (p.hung || p.limp) root = p.hang;
            if (p.limp) bp = *p.limp; else { solveHuman(skeleton(p.outfit.female), pose, bp); blendRecovery(p, bp); }
            drawHumanPosed(r, root, bp, pose, p.outfit, cam);
        }
        if (p.state == Ped::Dead && p.timer > 0.6f && p.rag) {
            // blood pool spreading under the body
            float k = std::min(1.f, (p.timer - 0.6f) / 7.f);
            float gy = p.body[1].y - 0.14f;
            mat4 m = glm::translate(mat4(1.f), vec3(p.body[1].x, gy, p.body[1].z)) * glm::rotate(mat4(1.f), p.pose.seed, vec3(0, 1, 0)) *
                     glm::scale(mat4(1.f), vec3(0.2f + 0.45f * std::sqrt(k)));
            InstanceData inst = makeInstance(m, cam);
            inst.color = vec4(0.050f, 0.002f, 0.002f, 1);
            inst.params.y = MAT_PAINT + 1; // glossy
            r.draw(poolMesh(), inst, false);
        }
    }
    for (auto& pk : pickups) {
        // a few loose notes and a banded bundle on the ground, catching the light now and then
        float turn = pk.pos.x * 7.f + pk.pos.z * 3.f, glint = std::pow(std::max(0.f, std::sin(pk.age * 2.6f)), 6.f);
        struct Bit { float x, z, yaw; vec3 size; float y; uint32_t col; };
        static const Bit BITS[] = {{0, 0, 0, {0.160f, 0.030f, 0.072f}, 0.017f, 0x7d9a78}, {0, 0, 0, {0.030f, 0.032f, 0.074f}, 0.0175f, 0xe6dfc8},
                                   {0.15f, 0.06f, 0.7f, {0.155f, 0.004f, 0.068f}, 0.004f, 0x8aa684}, {-0.12f, 0.10f, 2.1f, {0.155f, 0.004f, 0.068f}, 0.005f, 0x809c7c}};
        mat4 at = glm::rotate(glm::translate(mat4(1.f), pk.pos - vec3(0, 0.29f, 0)), turn, vec3(0, 1, 0));
        for (auto& b : BITS) {
            mat4 m = glm::scale(glm::rotate(glm::translate(at, vec3(b.x, b.y, b.z)), b.yaw, vec3(0, 1, 0)), b.size);
            InstanceData inst = makeInstance(m, cam);
            inst.color = vec4(glm::pow(rgb(b.col), vec3(2.2f)), 1);
            inst.params.x = 0.05f + 0.45f * glint;
            r.draw(cube, inst, false);
        }
    }
}
