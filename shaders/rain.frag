#version 450
layout(location = 0) in float vAlpha;
layout(location = 1) in vec3 vLight;
layout(location = 2) in float vU;
layout(location = 0) out vec4 outColor;
#ifdef RICH
layout(location = 1) out float outFresh;
#endif
void main() {
    float a = vAlpha * (1.0 - vU * vU) * 0.28;
    outColor = vec4(vLight, a);
#ifdef RICH
    outFresh = min(a * 4.0, 1.0);
#endif
}
