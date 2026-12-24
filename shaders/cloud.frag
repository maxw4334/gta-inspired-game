#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Sunlight left under the clouds, for a square of ground around the camera (see cloudShade).
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
    vec2 cp = g.weatherInfo.zw + vUV * CLOUD_MAP + g.sunDir.xz / max(g.sunDir.y, 0.02) * CLOUD_H;
    float cover = weatherAt(cp).r;
    outColor = vec4(1.0 - cloudDensity(cp, cover) * mix(0.7, 0.97, cover)); // thick cloud blocks nearly all of it
}
