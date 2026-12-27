// Link with miniaudio. Supply a folder containing a non-silent test track.
#include "audio/radio.h"
#include "audio/levels.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main(int argc, char** argv) {
    assert(argc == 2);
    AudioLevels levels;
    levels.set(0,-2); levels.set(1,50); levels.set(2,103);
    assert(levels.sfx==0 && levels.music==50 && levels.cars==100);
    CarRadio radio;
    radio.start(std::filesystem::u8path(argv[1]),48000);
    radio.enable(true);
    float peak=0, block[128];
    for (int i=0;i<600 && peak<0.005f;++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        for(int j=0;j<30;j++) {
            radio.read(block,64);
            for(float v:block) { assert(std::isfinite(v)); peak=std::max(peak,std::abs(v)); }
        }
    }
    std::printf("peak %f\n",peak);
    assert(peak>=0.005f && radio.status==CarRadio::Playing);
    radio.enable(false);
    for(int i=0;i<60;i++) radio.read(block,64);
    for(float v:block) assert(v==0);
}
