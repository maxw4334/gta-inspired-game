// How far apart ankles and knees stay, standing and moving, and whether they cross. From the repository's root:
//   g++ -std=c++20 -O2 -Isrc -I<glm> -I<json>/single_include -I<volk> -I<vma>/include -I<Vulkan-Headers>/include tools/legs_check.cpp src/game/mocap.cpp src/game/human_anim.cpp -o legs_check && ./legs_check
#include "game/mocap.h"
#include "game/weapons.h"
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <functional>
void logInfo(const char* f, ...) {} void logError(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
bool loadGameFile(const char* p, std::string& out) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream s; s << f.rdbuf(); out = s.str(); return true; }
int main() {
  mocap::load(); const Skeleton& sk = skeleton(false); printf("hip half width %.1f cm\n", sk.hipX*100);
  struct Case { const char* n; std::function<vec2(float)> want; std::function<float(float)> spin; float aim; };
  auto z=[](float){return 0.f;}; auto V=[](float x,float y){return [=](float){return vec2(x,y);};};
  std::vector<Case> cs{{"stand",V(0,0),z,0},{"walk 1.6",V(0,1.6),z,0},{"walk 2.4",V(0,2.4),z,0},{"jog 3.2",V(0,3.2),z,0},{"sprint 5.5",V(0,5.5),z,0},{"back 1.7",V(0,-1.7),z,0},{"strafe L",V(1.7,0),z,0},{"strafe R",V(-1.7,0),z,0},{"diag",V(1.2,1.2),z,0},
   {"start/stop",[](float t){return std::fmod(t,3.f)<1.5f?vec2(0,1.6):vec2(0);},z,0},{"jog/stop",[](float t){return std::fmod(t,3.f)<1.5f?vec2(0,3.2):vec2(0);},z,0},{"turn on spot",V(0,0),[](float t){return std::fmod(t,3.f)<0.5f?3.f:0.f;},0},{"walk+turn",V(0,1.6),[](float t){return std::sin(t*1.5f)*2.f;},0},{"jog+turn",V(0,3.2),[](float t){return std::sin(t*1.5f)*2.f;},0},{"aim stand",V(0,0),z,1},{"aim walk",V(0,1.6),z,1},{"aim strafe",V(1.6,0),z,1}};
  for (auto& c : cs) { float amin=9,asum=0,kmin=9,ksum=0,val=-9,vsum=0,fy=-9; int n=0,cross=0,pinch=0;
    for (int seed=0; seed<4; seed++) { HumanPose p; p.seed=seed*0.23f+0.05f; FootPlanter feet; mocap::Mover mv; vec3 pos(0); vec2 v(0); float yaw=0; const float dt=1/60.f; if(c.aim){p.aim=1;p.weapon=W_PISTOL;}
      for (float t=0;t<18;t+=dt) { vec2 w=c.want(t); v+=(w-v)*(1-std::exp(-6*dt)); if (glm::length(w)<0.1f&&glm::length(v)<0.05f) v=vec2(0); float sp=c.spin(t); yaw+=sp*dt; vec3 R(std::cos(yaw),0,-std::sin(yaw)),F(std::sin(yaw),0,std::cos(yaw)); vec3 wv=R*v.x+F*v.y; pos+=wv*dt;
        p.advance(dt,wv,yaw); p.time+=dt; mv.step(p,w,sp,mocap::Street,1.f,dt,12); feet.step(sk,p,pos,yaw,dt); BonePose b; solveHuman(sk,p,b); if(t<2) continue; n++;
        float hL=b.b[B_THIGH_L].p.x,hR=b.b[B_THIGH_R].p.x,kL=b.b[B_SHIN_L].p.x,kR=b.b[B_SHIN_R].p.x,aL=b.b[B_FOOT_L].p.x,aR=b.b[B_FOOT_R].p.x; float a=aL-aR,k=kL-kR; amin=std::min(amin,a);asum+=a;kmin=std::min(kmin,k);ksum+=k; if(a<0.02f)cross++; if(k<0.10f)pinch++;
        for(int i=0;i<2;i++){ float s=i?-1:1; const Xf&h=b.b[i?B_THIGH_R:B_THIGH_L],&kn=b.b[i?B_SHIN_R:B_SHIN_L],&an=b.b[i?B_FOOT_R:B_FOOT_L]; float f=(h.p.y-kn.p.y)/std::max(0.1f,h.p.y-an.p.y); float in=s*(glm::mix(h.p.x,an.p.x,saturate(f))-kn.p.x); val=std::max(val,in); vsum+=in*0.5f; vec3 z=an.q*vec3(1,0,0); fy=std::max(fy,-s*std::atan2(-z.z,z.x)); } } }
    printf("%-13s ankles apart avg %5.1f min %5.1f | knees avg %5.1f min %5.1f | knee inside line avg %4.1f max %4.1f | toe-in max %3.0f | crossed %2d%% pinched %2d%%\n",c.n,asum/n*100,amin*100,ksum/n*100,kmin*100,vsum/n*100,val*100,fy*57.3f,100*cross/n,100*pinch/n); }
}
