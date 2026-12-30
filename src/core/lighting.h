#pragma once
#include <algorithm>
#include <cmath>
#include <string>

namespace lighting {
inline constexpr int rates[] = {0,60,90,120,144};
struct Options {
    int ssr = 0, gi = 0;
    bool rtReflections = false, rtShadows = false;
    int targetFps = 120;
    static int rateIndex(int fps) {
        for (int i=0;i<5;++i) if (rates[i]==fps) return i;
        return 3;
    }
    void sanitize() {
        ssr=std::clamp(ssr,0,2); gi=std::clamp(gi,0,2);
        targetFps=rates[rateIndex(targetFps)];
    }
    Options effective(bool supported) const {
        Options o=*this;
        o.sanitize();
        if (!supported) o.rtReflections=o.rtShadows=false;
        return o;
    }
    int preset() const {
        if (rtReflections || rtShadows)
            return rtReflections && rtShadows && ssr==2 && gi==2 ? 3 : 4;
        return ssr==gi ? ssr : 4;
    }
    std::string label(int row,bool supported) const {
        const auto o=effective(supported);
        static const char* names[]={"Original","Performance","High","Hybrid RT","Custom"};
        static const char* levels[]={"Off","Low","High"};
        if (row==0) return std::string("Lighting preset: ")+names[o.preset()];
        if (row==1) return std::string("Screen space reflections: ")+levels[o.ssr];
        if (row==2) return std::string("Bounced light: ")+levels[o.gi];
        if (row==3 || row==4) return std::string(row==3?"RT reflections: ":"RT contact shadows: ")+
            (!supported?"Unavailable":(row==3?o.rtReflections:o.rtShadows)?"On":"Off");
        if (row==5) {
            if (!o.rtReflections && !o.rtShadows) return "Ray budget: Inactive";
            return o.targetFps ? "Ray budget: Target "+std::to_string(o.targetFps)+" FPS" : "Ray budget: Fixed";
        }
        return {};
    }
    void step(int row,int dir,bool supported) {
        if (!dir) return;
        sanitize();
        auto cycle=[dir](int i,int n){return (i+n+(dir>0?1:-1))%n;};
        if (row==0) {
            int n=supported?4:3, i=effective(supported).preset();
            int p=i==4?(dir>0?0:n-1):cycle(i,n);
            gi=ssr=std::min(p,2);
            rtReflections=rtShadows=p==3;
        } else if (row==1) ssr=cycle(ssr,3);
        else if (row==2) gi=cycle(gi,3);
        else if (supported && row==3) rtReflections=!rtReflections;
        else if (supported && row==4) rtShadows=!rtShadows;
        else if (supported && row==5 && (rtReflections || rtShadows))
            targetFps=rates[cycle(rateIndex(targetFps),5)];
    }
};

// One instance per view. Feed completed GPU timestamps, never present wait.
// Quantized changes keep sample patterns stable. Recover more slowly than we cut.
struct Budget {
    int target=-1, level=4;
    float mean=0, over=0, spare=0;
    float update(float gpuMs,float dtSeconds,int targetFps) {
        if (target!=targetFps) { *this=Budget{}; target=targetFps; }
        if (target<=0) return 1.f;
        if (!std::isfinite(gpuMs) || gpuMs<=0 || !std::isfinite(dtSeconds) ||
            dtSeconds<=0 || dtSeconds>.25f) {
            mean=over=spare=0;
            return .25f*level;
        }
        const float ratio=std::min(2.f,gpuMs*target*.001f);
        if (mean==0) mean=ratio;
        mean+=(ratio-mean)*(1.f-std::exp(-dtSeconds/.12f));
        over=mean>.97f ? over+dtSeconds : 0;
        spare=mean<.78f ? spare+dtSeconds : 0;
        if (over>=.22f && level>1) { --level; over=0; }
        if (spare>=1.25f && level<4) { ++level; spare=0; }
        return .25f*level;
    }
};
}
