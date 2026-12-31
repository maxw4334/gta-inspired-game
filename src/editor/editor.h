#pragma once
#include "builder/layer.h"
#include "game/game.h"
#include "world/prefabs.h"
#include <string>
#include <vector>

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
    enum class Pick { None, Placed, Note, Building, Road, Mark };
    Game game; Renderer* renderer = nullptr; Input* input = nullptr; SDL_Window* window = nullptr;
    builder::Layer layer, saved; std::vector<builder::Layer> past, ahead;
    builder::Document survey;      // what the city generator made: to look at, not to move
    std::string toast; float toastT = 0; float ui = 1;
    // the view
    vec3 target{0}; float yaw = PI, pitch = -0.9f, dist = 120; vec2 mouse{0}; bool flying = false; float fov = 0.9f; mat4 view{1.f}, proj{1.f}; vec3 eye{0};
    int speed = 0;                 // 0: time stands still
    // what is chosen, what is in the hand
    Pick pick = Pick::None; std::string picked; int pickedAt = -1; std::string holding; bool noting = false; float turn = 0; bool dragging = false, typing = false; builder::Layer beforeDrag; int tool = 0; bool snapRoad = true, snapGrid = false, tilt = false; char filter[64] = {}; bool names = true, tried = false;
    std::vector<std::string> warnings; std::string warnedFor;
    uint64_t sheet = 0; Image img; VkSampler smp = VK_NULL_HANDLE; std::vector<int> cells; bool playCar = false; std::string playModel = "sedan"; vec3 keepTarget{0};

    void camera(float dt); void windows(); void toolbar(); void shelf(); void inspector(); void notes(); void look(); void help(); void overlay(); void shortcuts(); void order();
    Ray ray(vec2 at) const; Hit ground(const Ray& r); bool onScreen(vec3 p, vec2& at) const;
    void click(vec2 at); void put(vec3 at); Placed ghost(vec3 at); void sites(const std::string& model, float slope); void toRoad(Placed& p) const;
    void remember(); void changed(); void undo(); void redo(); bool save(); bool dirty() const; void say(const std::string& s) { toast = s; toastT = 3.5f; }
    builder::Object* chosen(); builder::Note* chosenNote(); void go(vec3 to, float d = 0); void remove(); void twin(); void drop();
    std::vector<std::string> check(const builder::Object& o) const; std::string newId(const char* kind) const;
    void play(); void stop(); std::vector<std::string> roles() const; void makeSheet(); void frameBox(vec3 c, vec3 h, quat q, uint32_t col, float w = 2) const; void line(vec3 a, vec3 b, uint32_t col, float w) const;
    static const char* nameOf(const std::string& model);
};
