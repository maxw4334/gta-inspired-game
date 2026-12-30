#pragma once
#include <algorithm>
#include <cmath>
namespace axle {
// Contact patch forces (N). Transfer only unused demand, within coupling capacity.
struct Pull { float front, rear; };
inline Pull split(float demand, float front, float rear, float bias, float coupling) {
    float f = demand*bias, r = demand-f;
    float shift = std::min(coupling*demand, std::max(0.f, f-front));
    float back = std::min(coupling*demand, std::max(0.f, r-rear));
    return {std::min(front,f-shift+back),std::min(rear,r+shift-back)};
}
// The clutch between the axles closes on demand: a pump has to build pressure first, and lets go more gently than it bites.
// spin: how far the axle that is always driven asks for more than its tyres hold (0..); throttle: closed a little in advance, pulling away.
inline float couple(float lock, float spin, float throttle, float speed, float dt) {
    const float ahead = .30f*throttle*std::clamp(1.f-speed/14.f,0.f,1.f);
    const float want = std::clamp(std::max(ahead, spin*4.f),0.f,1.f);
    return lock+(want-lock)*(1.f-std::exp(-dt/(want>lock ? .10f : .32f)));
}
// What sits between the axles.
enum Centre { ClutchPack, Torsen, Symmetrical, Locked, TwoMotors };
inline Centre centreOf(const char* name) {
    switch (name && *name ? name[0]+name[1] : 0) { case 't'+'o': return Torsen; case 's'+'y': return Symmetrical; case 'l'+'o': return Locked; case 'm'+'o': return TwoMotors; default: return ClutchPack; }
}
// How far it is closed now. The clutch pack rides on one axle and brings the other in as slip and throttle ask for it; worm gears
// answer the same instant; the symmetrical one is never fully open and evens out in a blink; two motors have only a computer between.
inline float centre(Centre kind, float lock, float spin, float throttle, float speed, bool loose, float dt) {
    const auto to = [&](float want, float tau) { return lock+(std::clamp(want,0.f,1.f)-lock)*(1.f-std::exp(-dt/tau)); };
    switch (kind) {
    case Torsen: return std::clamp(spin*6.f,0.f,1.f);
    case Symmetrical: return to(std::max(.45f,spin*5.f),.05f);
    case Locked: return to(loose||spin>.02f ? 1.f : .55f,.15f); // left engaged on the road it still lets go a little; off it, solid
    case TwoMotors: return to(spin*5.f,.02f);
    default: return couple(lock,spin,throttle,speed,dt);
    }
}
// Both axles turning alike while the front one has further to go round a tight bend: the tyres scrub. Slowing, in m/s2, dry road only.
inline float scrub(float lock, float wheelAngle, float speed, float grip) {
    const float a = std::max(0.f,std::fabs(wheelAngle)-.14f);
    return 2.6f*lock*std::min(a,.45f)*std::clamp((grip-.75f)/.2f,0.f,1.f)*std::clamp(speed/1.5f,0.f,1.f)*std::clamp((13.f-speed)/5.f,0.f,1.f);
}
// Section width in metres and aspect ratio in percent. Taller sidewalls flex further before peak force.
inline float flex(float width, float profile) {
    return std::clamp((width*profile*.01f-.12f)/.06f,-1.f,1.f);
}
inline float intervention(float yawError, float slide, float threshold) {
    return std::clamp(std::max((std::fabs(yawError)-.12f)/.5f,
                               (std::fabs(slide)-threshold)/.22f),0.f,1.f);
}
}
