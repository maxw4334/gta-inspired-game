#pragma once
#include <algorithm>
#include <cmath>
namespace armory {
enum class Slot { Sidearm, Longarm, Heavy, Throwable };
enum class Path { Contact, Hitscan, Bounce, Fire, Impact, Rocket };
enum Mod : unsigned { Suppressor=1, Extended=2, Optic=4 };
struct Projectile {
    Path path=Path::Hitscan;
    float speed=0,gravity=0,acceleration=0,fuse=0,power=0;
    bool impact() const{return path==Path::Fire || path==Path::Impact || path==Path::Rocket;}
    float tick(float& remaining,float dt)const{
        const float travel=std::min(std::max(0.f,remaining),std::max(0.f,dt));
        remaining-=travel;
        return travel;
    }
    template<class V> V step(V& velocity,float dt)const{
        auto a=V(0.f,-gravity,0.f);
        if(acceleration>0){
            float n=std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z);
            if(n>.001f)a=velocity*(acceleration/n);
        }
        V displacement=velocity*dt+a*(.5f*dt*dt);
        velocity=velocity+a*dt;
        return displacement;
    }
};
inline float alert(bool suppressed){return suppressed?9.f:45.f;}
inline float blast(float gap,float power){
    return power>0?std::clamp(1.f-gap/(10.f*power),0.f,1.f):0.f;
}
inline float impulseScale(float strength,float power,float exposure){
    return strength*strength*std::min(1.5f,power)*exposure;
}
inline float carDamage(float gap,float power,bool secondary,float exposure){
    if(power<=0)return 0;
    return std::max(0.f,1.5f-gap/(4.2f*power))*(secondary?.75f:1.f)*exposure;
}
inline bool ignite(float harm,float remaining,bool protectedCar,bool wreck){
    return !wreck && !protectedCar && harm>0 && harm>=remaining;
}
}
