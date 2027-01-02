#pragma once
#include "builder/layer.h"
#include "game/game.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include "game/map_authoring_ui.h"
#include "world/prefabs.h"
#include <string>
#include <future>
#include <vector>

inline float rayBox(vec3 from, vec3 dir, vec3 c, vec3 h, quat q) { // how far along, or -1
    const quat i = glm::conjugate(q); const vec3 o = i * (from - c), d = i * dir; float a = 0, b = 1e9f;
    for (int k = 0; k < 3; k++) { if (std::fabs(d[k]) < 1e-7f) { if (std::fabs(o[k]) > h[k]) return -1; continue; } float s = (-h[k] - o[k]) / d[k], t = (h[k] - o[k]) / d[k]; if (s > t) std::swap(s, t); a = std::max(a, s); b = std::min(b, t); if (a > b) return -1; }
    return a;
}

// Breakaway World Builder: the map from above, things to put on it, notes to pin to it, and the game itself to try it in. A program
// of its own for computers (breakaway_editor); it runs the same Game, so what is seen here is what the game shows.
class Editor {
public:
    bool init(Renderer* r, Input* in, SDL_Window* w, GameStartOptions o);
    void event(const SDL_Event& e);
    void frame(float dt);          // everything between two pictures
    void shutdown();
    bool wantsQuit = false, playing = false;
    void askQuit();                // offers to save first
    std::string script;            // tests: one order a frame, see order()

private:
    struct Ray { vec3 from, dir; };
    struct Hit { bool on = false; vec3 at{0}, normal{0, 1, 0}; };
    enum class Pick { None, Placed, Note, Building, Road, Mark, Drawn, Junction };
    enum class Mode { Select, Bulldoze, Roads, Ground, Water, Foliage };
    map_authoring::Panel author; // GPT's mission editor
    Game game; Renderer* renderer = nullptr; Input* input = nullptr; SDL_Window* window = nullptr;
    builder::Layer layer, saved; std::vector<builder::Layer> past, ahead;
    // Changes to the city itself are built on another thread and put in place when ready
    std::future<std::unique_ptr<World::Next>> building; builder::Layer inWork, standing; double workFrom = 0;
    Mode mode = Mode::Select; unsigned targets = 31;  // what the bulldozer takes: a bit for each of WHAT
    struct Target { int what = -1; int index = -1; std::string id; vec3 at{0}; }; // what: 0 buildings, 1 container yards, 2 roads, 3 small things, 4 placed by hand
    vec2 boxFrom{0}; bool boxing = false; std::vector<Target> aimed; std::string denied;
    // the road in the hand
    std::string kind = "street", groundIn = "parking", leave; int shape = 0; std::vector<vec3> bends; float lift = 0, ringSize = 18; bool pinsOnly = false; int hoverNote = -1;
    // more ways to draw (roads.cpp). shape: 0 straight, 1 curve, 2 freeform, 3 roundabout, 4 rectangle of ground, 5 continuous, 7 replace, 8 intersections, 9 ground of any shape
    bool snapGeo = true, snap90 = true, snapGuide = true, parallel = false, showTraffic = false, showUnder = false; float liftStep = 2.5f, apart = 24, stampTurn = 0; std::string stamp = "roundabout_m"; vec2 heading{0}; std::vector<std::pair<vec2, vec2>> guides; int areaNode = -1; std::vector<vec2> areaNow;
    float stampSize(const char* what, float otherwise) const; std::vector<vec3> course(std::vector<vec3> c) const; std::vector<vec3> beside(const std::vector<vec3>& s) const; float roadHeight(vec3 p) const; void readout(const std::vector<vec3>& s, const std::vector<vec3>& c, const char* name, const std::string& hint, const std::string& why, int lots, bool wet); bool guideline(vec2& q);
    bool showVolume = false; void trafficRead(); void trafficView(); void trafficPanel(); void trafficCard(int edge, int from, bool full); bool trafficPick(); void trafficOrder(int jam); bool inSight(vec3 p, uint64_t key); std::string wayName(int edge, int from) const; // traffic_view.cpp
    void streetBlock(const RoadEdge& e); void nameStreet(const std::string& id, std::string root, const std::string& suffix, bool lock); void streetLabels(); std::string nameFor, nameRoot, nameEnd; bool nameLock = false; // names of streets
    void replaceTool(); std::vector<builder::RoadRow> stamped(vec2 c, float turnBy, bool ownStreet) const; void stampTool(); std::string areaWhy(const std::vector<vec2>& r, std::vector<int>& lost, const std::string& what) const; void areaShape(const std::vector<vec2>& r, uint32_t col, bool closed) const; void areaTool(); void commitArea(const std::string& id, const std::vector<vec2>& r); bool areaHandles(); void overlays();
    // bridges: the points of the one that is chosen, each to be pulled up or down
    int liftNode = -1; float liftFrom = 0, liftTo = 0; vec2 liftMouse{0}; std::vector<int> bridgeNodes() const; bool bridgeHandles(); void setHeight(vec2 at, float y);
    // the brush for the ground
    int brush = 0; float brushSize = 24, brushForce = 2; std::vector<vec3> stroke; std::vector<float> coming; void groundTool(); void groundPanel();
    // lakes, creeks and trees (nature_tool.cpp)
    builder::WaterRow pond; int waterShape = 0; float stampR = 14, surfaceWish = 2, wish[3] = {12, 1.8f, .3f}; /* width, depth, flow */ bool waterAuto = true; std::string waterPicked; int waterNode = -1; builder::Layer waterBefore; void waterTool(); void waterPanel(); void waterDraw(const builder::WaterRow& w, uint32_t col, bool closed, bool boats); builder::WaterRow* water(); void waterDone();
    builder::FoliageRow plants; std::vector<vec2> brushing; void foliageTool(); void foliagePanel();
    std::string toast; float toastT = 0; float ui = 1;
    // the view
    vec3 target{0}; float yaw = PI, pitch = -0.9f, dist = 120; vec2 mouse{0}; bool flying = false; float fov = 0.9f; mat4 view{1.f}, proj{1.f}; vec3 eye{0};
    int speed = 0;                 // 0: time stands still
    // what is chosen, what is in the hand
    Pick pick = Pick::None; std::string picked; int pickedAt = -1; std::string holding; bool noting = false; float turn = 0; std::string turnedFor; bool dragging = false, typing = false; builder::Layer beforeDrag; int tool = 0; bool snapRoad = true, snapGrid = false, tilt = false; char filter[64] = {}; bool names = true, tried = false;
    std::vector<std::string> warnings; std::string warnedFor;
    uint64_t sheet = 0; Image img; VkSampler smp = VK_NULL_HANDLE; std::vector<int> cells; bool playCar = false; std::string playModel = "sedan"; vec3 keepTarget{0};

    void camera(float dt); void windows(); void toolbar(); void shelf(); void inspector(); void notes(); void look(); void help(); void overlay(); void shortcuts(); void order();
    void rebuild(); void settle(); bool cityDiffers(const builder::Layer& a, const builder::Layer& b) const; Target aim(const Ray& r, bool fixedToo = false) const; std::vector<Target> inBox(vec2 a, vec2 b) const; void raze(const std::vector<Target>& t); void outline(const Target& t, uint32_t col) const; void bulldozer(); void roadTool(); void roadPanel(); vec3 snapRoad_(vec3 p, std::string& say); std::vector<vec3> sampled(const std::vector<vec3>& c) const; bool vet(const std::vector<vec3>& p, float width, std::vector<int>& lost, std::string& why) const; void commitRoad(); void setMode(Mode m); const WorldData::Lot* lotAt() const; float groundAt(vec2 p);
    Ray ray(vec2 at) const; Hit ground(const Ray& r); bool onScreen(vec3 p, vec2& at) const;
    void click(vec2 at); void put(vec3 at); Placed ghost(vec3 at); void sites(const std::string& model, float slope); bool toRoad(Placed& p, float by, bool move) const; void spin(float degrees); void facing(const Placed& p, uint32_t col) const;
    void remember(); void changed(); void undo(); void redo(); bool save(); bool dirty() const; void say(const std::string& s) { toast = s; toastT = 3.5f; }
    builder::Object* chosen(); builder::Note* chosenNote(); void go(vec3 to, float d = 0); void remove(); void twin(); void drop();
    std::vector<std::string> check(const builder::Object& o) const; std::string newId(const char* kind) const;
    void play(); void stop(); std::vector<std::string> roles() const; void makeSheet(); void frameBox(vec3 c, vec3 h, quat q, uint32_t col, float w = 2) const; void line(vec3 a, vec3 b, uint32_t col, float w) const;
    static const char* nameOf(const std::string& model);
};
