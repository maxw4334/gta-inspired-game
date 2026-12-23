#pragma once
#include "game/physics.h"
#include "render/renderer.h"
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <map>

struct VehicleDef {
    std::string id, name, style;
    float mass = 1400;
    vec3 size{1.85f, 1.45f, 4.7f}; // width, height, length
    float clearance = 0.3f, wheelRadius = 0.34f, wheelWidth = 0.24f, wheelbase = 2.75f, track = 1.58f;
    float torque = 450, maxRpm = 6000, maxSteer = 0.6f, suspFreq = 1.6f, grip = 1.3f;
    std::string drive = "fwd";
    std::vector<vec3> colors;
    int weight = 1;
    // GPU meshes (shared by all vehicles of this type)
    GpuMesh* paintMesh = nullptr;
    GpuMesh* trimMesh = nullptr;
};

class VehicleLibrary {
public:
    bool load(Renderer& r);
    void destroy(Renderer& r);
    const VehicleDef* get(const std::string& id) const;
    const VehicleDef* randomCivilian(Rng& rng) const;
    std::vector<VehicleDef> defs;
    GpuMesh* wheelMesh = nullptr;
};

// Camera-relative instance from a world matrix.
InstanceData makeInstance(const mat4& m, dvec3 cam);

struct VehicleInput { float throttle = 0, brake = 0, steer = 0; bool handbrake = false; };

class Vehicle {
public:
    Vehicle(Physics& phys, const VehicleDef& def, vec3 pos, float yaw, vec3 paint);
    ~Vehicle();
    void setInput(const VehicleInput& in, float dt);
    void prePhysics(float dt);   // forces, input → controller
    void postPhysics();          // snapshot transforms for interpolation
    void render(Renderer& r, GpuMesh* wheelMesh, dvec3 camPos, float alpha, bool headlights) const;

    vec3 position() const { return curPos; }
    quat rotation() const { return curRot; }
    vec3 interpPosition(float a) const { return glm::mix(prevPos, curPos, a); }
    quat interpRotation(float a) const { return glm::slerp(prevRot, curRot, a); }
    vec3 velocity() const;
    vec3 forward() const { return curRot * vec3(0, 0, 1); }
    float speed() const { return glm::length(velocity()); }
    float yawRate() const; // rad/s about world up, + = turning left
    float forwardSpeed() const { return glm::dot(velocity(), forward()); }
    float rpm() const;
    int gear() const;
    float tireSlip() const { return slip; }
    float throttleAmount() const { return appliedThrottle; }
    void resetUpright();
    void place(vec3 pos, float yaw); // put it somewhere else, standing still
    vec3 doorPosition() const;  // where the driver gets in/out (left side)
    std::string debugWheels() const; // per-wheel contact / suspension info for diagnostics
    float bodyBottomOffset() const { return bodyHalfH; }
    JPH::BodyID bodyId() const { return body; }
    const VehicleDef& def;
    vec3 paint;
    bool braking = false;
    bool occupied = false;
    float upsideDownTimer = 0;
    bool playerDriving = false; // the player's car rights itself after a while upside down; others stay on their roof
    float tumble = 0;           // seconds left in which the anti-tip assist is off (after big hits and blasts)
    float sideTimer = 0;        // resting on its side
    float gripScale = 1.f;    // < 1 on wet roads
    float lastImpact = 0;     // magnitude of the latest sudden velocity change (for rumble)
    // damage: bullets / crashes / blasts lower health; below 25% the engine burns and the car explodes
    float health = 1400.f;
    bool wrecked = false;
    float burnTimer = -1.f;
    bool flatTyres = false;   // ran over a police spike strip: little grip until repaired
    void applyImpulse(vec3 impulse, vec3 at);

private:
    Physics& phys;
    JPH::BodyID body;
    JPH::Ref<JPH::VehicleConstraint> constraint;
    VehicleInput input;
    float steerSmoothed = 0;
    float appliedThrottle = 0;
    float slip = 0;
    vec3 prevPos{0}, curPos{0};
    quat prevRot{1, 0, 0, 0}, curRot{1, 0, 0, 0};
    vec3 lastVel{0};
    mat4 wheelLocal[4];
    float bodyHalfH = 0.5f;
};
