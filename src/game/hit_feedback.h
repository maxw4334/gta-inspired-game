#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <array>
#include <cmath>
#include <cstdint>

namespace hit_feedback {
struct Impact {
    glm::vec3 attackerPos{},shotDir{},worldPos{};
    glm::vec3 bonePos{},boneDir{}; // local to hitBone, unaffected by subsequent animation
    int hitBone=-1; // unresolved victim pose
    float damage=0;
    bool isArmorHit=false,isLethal=false;
    std::uint64_t sequence=0;
    void bind(int bone,glm::vec3 pos,glm::quat orientation,glm::vec3 contact,glm::vec3 direction){
        hitBone=bone;
        auto inv=glm::conjugate(orientation);
        bonePos=inv*(contact-pos);
        boneDir=inv*direction;
    }
    bool blood(int level)const{return level>0&&!isArmorHit&&damage>0;}
    bool decal(int level)const{return level>=2&&hitBone>=0&&blood(level);}
};
// Per actor, newest first. Read once per sequence for transient effects.
// No pointers into the raycast, pose or actor array survive the frame.
class History {
    std::array<Impact,8> entries{};
    unsigned count=0,write=0;
    std::uint64_t serial=0;
public:
    unsigned size()const{return count;}
    const Impact* newest(unsigned age=0)const{
        return age<count?&entries[(write+entries.size()-1-age)%entries.size()]:nullptr;
    }
    void clear(){count=write=0;}
    bool record(Impact hit,float before,float after,bool armor){
        float length=glm::length(hit.shotDir);
        if(!(before>0)||after>before||!std::isfinite(before)||!std::isfinite(after)||
           !(length>1e-6f)||!std::isfinite(length)||(!armor&&before==after))return false;
        hit.shotDir/=length;
        hit.damage=before-(after>0?after:0.f);
        hit.isLethal=after<=0;
        hit.isArmorHit=armor;
        hit.sequence=++serial;
        entries[write]=hit;
        write=(write+1)%entries.size();
        if(count<entries.size())++count;
        return true;
    }
};
}
