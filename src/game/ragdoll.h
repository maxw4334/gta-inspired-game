#pragma once
// Limp bodies: eleven jointed capsules per person, started from whatever pose they were in. Bodies that have come to
// rest are frozen (their physics is removed, the pose stays).
#include "game/human.h"
#include "game/physics.h"
#include <Jolt/Physics/Constraints/Constraint.h>
#include <array>

class Ragdolls {
public:
    void init(Physics* p) { phys = p; }
    // pose: bones in the space of (pos, yaw rotation q, scale). Returns a handle (> 0).
    int spawn(const BonePose& pose, vec3 pos, quat q, float scale, bool female, vec3 vel, vec3 kick, bool alive = false, bool out = false); // out: gone in an instant, nothing breaks the fall
    void push(int h, vec3 deltaV);               // shove the whole body (shots, blasts)
    void strike(int h, Bone b, vec3 at, vec3 dv); // a bullet into one part: that part goes, the rest is dragged after it
    void hurtAt(int h, Bone b, float awake);      // where the hand goes to, and for how long they keep moving
    // Bones in world units divided by the scale: draw with root = scale(getScale).
    bool pose(int h, float alpha, BonePose& out) const;
    float scale(int h) const;
    vec3 point(int h, Bone b) const;             // world position of the pelvis, chest or head body
    vec3 velocity(int h) const;
    bool resting(int h) const;                   // hardly moving, or frozen
    void release(int h);
    void postStep(float dt);                     // after every physics step
    void clear();
    vec3 watcher{0};                             // the three bodies nearest here get a working back, neck and hips; the rest go limp
    int active() const;

private:
    static constexpr int N = 11;
    struct Doll {
        int id = 0;
        float scale = 1, quiet = 0, age = 0;
        bool frozen = false;
        float len[4] = {}, worst = 0;            // debug trace
        std::array<JPH::BodyID, N> body;
        std::vector<JPH::Ref<JPH::Constraint>> joints;
        std::array<JPH::Constraint*, 4> core{};  // back, neck, hips
        bool tensed = false;
        std::vector<JPH::Constraint*> bends;     // knees and elbows, driven while the body gives way
        float slump = 0;                         // seconds left of giving way; after that it is only weight
        vec3 push{0};                            // the way they were knocked: they go down that way
        float settle = 0;                        // then the legs slide out
        float life = 0; bool alive = false;      // muscle left: hands go out to break the fall, thrown bodies curl up, the hurt hold themselves
        vec3 surface{0}; bool near_ = false;     // what they are about to hit, felt for a few times a second
        float lift = 0;                          // the most any part may go up at first: what threw them, no more
        float landed = 0;                        // seconds since they came down
        float woundedAt = 0;
        int wound = -1;                          // the part a hand holds
        int manner = 0; bool female = false;
        std::array<Xf, N> prev, cur;             // body transforms, world
        Xf rel[BONE_COUNT];                      // each bone relative to the body that carries it
    };
    Physics* phys = nullptr;
    std::vector<std::unique_ptr<Doll>> dolls;
    int nextId = 1;
    Doll* find(int h) const;
    void freeze(Doll& d);
    static float legLeft(const Doll& d, int side);
    void reflexes(Doll& d, float dt);
    void tense(Doll& d, bool on);
};
